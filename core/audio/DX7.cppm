export module HexKit:DX7;

import CommonLib;
import :Instruments;

export namespace HexKit {

// Yamaha's one-voice and packed 32-voice bulk dumps. Data is validated before
// touching the instrument, including the checksum over the complete bank.
struct DX7Patch {
	u8 data[155] { };
};

inline auto decode_dx7(
    CL::Span<char const> bytes, unsigned voice, DX7Patch &out) -> bool
{
	if (bytes.size() < 8 || static_cast<u8>(bytes[0]) != 0xf0
	    || static_cast<u8>(bytes[1]) != 0x43
	    || (static_cast<u8>(bytes[2]) & 0xf0) != 0
	    || static_cast<u8>(bytes[bytes.size() - 1]) != 0xf7)
		return false;

	u8 const format { static_cast<u8>(bytes[3]) };
	usize const length { usize(static_cast<u8>(bytes[4])) * 128
		+ static_cast<u8>(bytes[5]) };
	if (bytes.size() != length + 8
	    || !((format == 0 && length == 155)
	        || (format == 9 && length == 4096 && voice < 32)))
		return false;

	unsigned sum { };
	for (usize i { }; i < length; ++i) {
		auto const byte { static_cast<u8>(bytes[6 + i]) };
		if (byte >= 128)
			return false;
		sum += byte;
	}
	auto const checksum { static_cast<u8>(bytes[6 + length]) };
	if (checksum >= 128 || ((sum + checksum) & 127) != 0)
		return false;

	DX7Patch decoded;
	if (format == 0) {
		for (int i { }; i < 155; ++i)
			decoded.data[i] = static_cast<u8>(bytes[6 + i]);
	} else {
		auto const *packed { bytes.data() + 6 + voice * 128 };
		for (int op { }; op < 6; ++op) {
			auto const *source { packed + op * 17 };
			auto *dest { decoded.data + op * 21 };
			for (int i { }; i < 11; ++i)
				dest[i] = static_cast<u8>(source[i]);
			dest[11] = static_cast<u8>(source[11]) & 3;
			dest[12] = (static_cast<u8>(source[11]) >> 2) & 3;
			dest[13] = static_cast<u8>(source[12]) & 7;
			dest[20] = (static_cast<u8>(source[12]) >> 3) & 15;
			dest[14] = static_cast<u8>(source[13]) & 3;
			dest[15] = (static_cast<u8>(source[13]) >> 2) & 7;
			dest[16] = static_cast<u8>(source[14]);
			dest[17] = static_cast<u8>(source[15]) & 1;
			dest[18] = (static_cast<u8>(source[15]) >> 1) & 31;
			dest[19] = static_cast<u8>(source[16]);
		}
		for (int i { }; i < 8; ++i)
			decoded.data[126 + i] = static_cast<u8>(packed[102 + i]);
		decoded.data[134] = static_cast<u8>(packed[110]);
		decoded.data[135] = static_cast<u8>(packed[111]) & 7;
		decoded.data[136] = (static_cast<u8>(packed[111]) >> 3) & 1;
		for (int i { }; i < 4; ++i)
			decoded.data[137 + i] = static_cast<u8>(packed[112 + i]);
		decoded.data[141] = static_cast<u8>(packed[116]) & 1;
		decoded.data[142] = (static_cast<u8>(packed[116]) >> 1) & 7;
		decoded.data[143] = (static_cast<u8>(packed[116]) >> 4) & 7;
		decoded.data[144] = static_cast<u8>(packed[117]);
		for (int i { }; i < 10; ++i)
			decoded.data[145 + i] = static_cast<u8>(packed[118 + i]);
	}

	for (int op { }; op < 6; ++op) {
		auto const *v { decoded.data + op * 21 };
		for (int i { }; i < 11; ++i)
			if (v[i] > 99)
				return false;
		if (v[11] > 3 || v[12] > 3 || v[13] > 7 || v[14] > 3 || v[15] > 7
		    || v[16] > 99 || v[17] > 1 || v[18] > 31 || v[19] > 99
		    || v[20] > 14)
			return false;
	}
	for (int i { 126 }; i < 134; ++i)
		if (decoded.data[i] > 99)
			return false;
	if (decoded.data[134] > 31 || decoded.data[135] > 7 || decoded.data[136] > 1
	    || decoded.data[137] > 99 || decoded.data[138] > 99
	    || decoded.data[139] > 99 || decoded.data[140] > 99
	    || decoded.data[141] > 1 || decoded.data[142] > 5
	    || decoded.data[143] > 7 || decoded.data[144] > 48)
		return false;

	out = decoded;
	return true;
}

inline void apply_dx7(DX7Patch const &patch, ParameterStore &parameters,
    CL::FixedString<12> &name)
{
	auto const *data { patch.data };
	MatrixFM::apply_preset(parameters, data[134] + 7);
	parameters.set(MatrixFMVoice::dx_mode_index, 1);
	for (int op { }; op < 6; ++op) {
		auto const *source { data + (5 - op) * 21 };
		int const base { MatrixFMVoice::operator_base
			+ op * MatrixFMVoice::operator_stride };
		parameters.set(base, 0);
		parameters.set(base + 3,
		    source[16] == 0
		        ? 0
		        : static_cast<u8>(
		              255.0 * CL::Math::pow(10.0, (int(source[16]) - 99) * .024)
		              + .5));
		parameters.set(base + 5, 0);
		parameters.set(base + 7, source[17]);
		parameters.set(MatrixFMVoice::reset_base + op, data[136]);
		for (int i { }; i < 8; ++i)
			parameters.set(
			    MatrixFMVoice::dx_envelope_base + op * 8 + i, source[i]);
		for (int i { }; i < 3; ++i)
			parameters.set(
			    MatrixFMVoice::dx_frequency_base + op * 3 + i, source[18 + i]);
	}

	auto const routing { MatrixFM::algorithm(data[134] + 7) };
	if (routing.feedback[0] && routing.feedback[1]) {
		int const source { routing.feedback[0] - '1' };
		int const dest { routing.feedback[1] - '1' };
		parameters.set(MatrixFMVoice::matrix_base + source * 6 + dest,
		    static_cast<u8>(data[135] * 32 / 7));
	}
	char label[10];
	usize length { 10 };
	for (usize i { }; i < 10; ++i)
		label[i] = data[145 + i] >= 32 && data[145 + i] <= 126
		    ? static_cast<char>(data[145 + i])
		    : ' ';
	while (length && label[length - 1] == ' ')
		--length;
	name = CL::FixedString<12>(CL::StringView(label, length));
}

inline auto load_dx7(CL::PathView path, unsigned voice,
    ParameterStore &parameters, CL::FixedString<12> &name) -> bool
{
	auto file { CL::fs::File::open(path) };
	if (file.is_err())
		return false;
	auto size { file->seek(0, CL::fs::SeekFrom::End) };
	if (size.is_err() || (*size != 163 && *size != 4104)
	    || file->seek(0, CL::fs::SeekFrom::Start).is_err())
		return false;
	char bytes[4104];
	usize offset { };
	while (offset < *size) {
		auto read { file->read(
			CL::Span<char>(bytes + offset, *size - offset)) };
		if (read.is_err() || !*read)
			return false;
		offset += *read;
	}
	DX7Patch patch;
	if (!decode_dx7(CL::Span<char const>(bytes, offset), voice, patch))
		return false;
	apply_dx7(patch, parameters, name);
	return true;
}

} // namespace HexKit
