export module HexKit:MatrixFM;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :MatrixFMVoice;

export namespace HexKit {

namespace InstrumentParameters {
inline ParameterDefinition const matrixfm[] {
	{ "OPS", "Active operators", 2, 1, 6 },
	{ "VOL", "Volume", 192 },
	{ "PAN", "Pan", 128 },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
	{ "1W", "Operator 1 Waveform", 0, 0, 5 },
	{ "1C", "Operator 1 Coarse", 1, 0, 255 },
	{ "1F", "Operator 1 Fine cents", 128, 0, 255 },
	{ "1L", "Operator 1 Level", 255, 0, 255 },
	{ "1O", "Operator 1 Carrier output", 255, 0, 255 },
	{ "1P", "Operator 1 Phase offset", 0, 0, 255 },
	{ "1D", "Operator 1 Pulse width", 128, 0, 255 },
	{ "1M", "Operator 1 Fixed frequency mode", 0, 0, 1 },
	{ "2W", "Operator 2 Waveform", 0, 0, 5 },
	{ "2C", "Operator 2 Coarse", 1, 0, 255 },
	{ "2F", "Operator 2 Fine cents", 128, 0, 255 },
	{ "2L", "Operator 2 Level", 255, 0, 255 },
	{ "2O", "Operator 2 Carrier output", 0, 0, 255 },
	{ "2P", "Operator 2 Phase offset", 0, 0, 255 },
	{ "2D", "Operator 2 Pulse width", 128, 0, 255 },
	{ "2M", "Operator 2 Fixed frequency mode", 0, 0, 1 },
	{ "3W", "Operator 3 Waveform", 0, 0, 5 },
	{ "3C", "Operator 3 Coarse", 1, 0, 255 },
	{ "3F", "Operator 3 Fine cents", 128, 0, 255 },
	{ "3L", "Operator 3 Level", 255, 0, 255 },
	{ "3O", "Operator 3 Carrier output", 0, 0, 255 },
	{ "3P", "Operator 3 Phase offset", 0, 0, 255 },
	{ "3D", "Operator 3 Pulse width", 128, 0, 255 },
	{ "3M", "Operator 3 Fixed frequency mode", 0, 0, 1 },
	{ "4W", "Operator 4 Waveform", 0, 0, 5 },
	{ "4C", "Operator 4 Coarse", 1, 0, 255 },
	{ "4F", "Operator 4 Fine cents", 128, 0, 255 },
	{ "4L", "Operator 4 Level", 255, 0, 255 },
	{ "4O", "Operator 4 Carrier output", 0, 0, 255 },
	{ "4P", "Operator 4 Phase offset", 0, 0, 255 },
	{ "4D", "Operator 4 Pulse width", 128, 0, 255 },
	{ "4M", "Operator 4 Fixed frequency mode", 0, 0, 1 },
	{ "5W", "Operator 5 Waveform", 0, 0, 5 },
	{ "5C", "Operator 5 Coarse", 1, 0, 255 },
	{ "5F", "Operator 5 Fine cents", 128, 0, 255 },
	{ "5L", "Operator 5 Level", 255, 0, 255 },
	{ "5O", "Operator 5 Carrier output", 0, 0, 255 },
	{ "5P", "Operator 5 Phase offset", 0, 0, 255 },
	{ "5D", "Operator 5 Pulse width", 128, 0, 255 },
	{ "5M", "Operator 5 Fixed frequency mode", 0, 0, 1 },
	{ "6W", "Operator 6 Waveform", 0, 0, 5 },
	{ "6C", "Operator 6 Coarse", 1, 0, 255 },
	{ "6F", "Operator 6 Fine cents", 128, 0, 255 },
	{ "6L", "Operator 6 Level", 255, 0, 255 },
	{ "6O", "Operator 6 Carrier output", 0, 0, 255 },
	{ "6P", "Operator 6 Phase offset", 0, 0, 255 },
	{ "6D", "Operator 6 Pulse width", 128, 0, 255 },
	{ "6M", "Operator 6 Fixed frequency mode", 0, 0, 1 },
	{ "11", "Operator 1 to 1", 0 },
	{ "12", "Operator 1 to 2", 0 },
	{ "13", "Operator 1 to 3", 0 },
	{ "14", "Operator 1 to 4", 0 },
	{ "15", "Operator 1 to 5", 0 },
	{ "16", "Operator 1 to 6", 0 },
	{ "21", "Operator 2 to 1", 64 },
	{ "22", "Operator 2 to 2", 0 },
	{ "23", "Operator 2 to 3", 0 },
	{ "24", "Operator 2 to 4", 0 },
	{ "25", "Operator 2 to 5", 0 },
	{ "26", "Operator 2 to 6", 0 },
	{ "31", "Operator 3 to 1", 0 },
	{ "32", "Operator 3 to 2", 0 },
	{ "33", "Operator 3 to 3", 0 },
	{ "34", "Operator 3 to 4", 0 },
	{ "35", "Operator 3 to 5", 0 },
	{ "36", "Operator 3 to 6", 0 },
	{ "41", "Operator 4 to 1", 0 },
	{ "42", "Operator 4 to 2", 0 },
	{ "43", "Operator 4 to 3", 0 },
	{ "44", "Operator 4 to 4", 0 },
	{ "45", "Operator 4 to 5", 0 },
	{ "46", "Operator 4 to 6", 0 },
	{ "51", "Operator 5 to 1", 0 },
	{ "52", "Operator 5 to 2", 0 },
	{ "53", "Operator 5 to 3", 0 },
	{ "54", "Operator 5 to 4", 0 },
	{ "55", "Operator 5 to 5", 0 },
	{ "56", "Operator 5 to 6", 0 },
	{ "61", "Operator 6 to 1", 0 },
	{ "62", "Operator 6 to 2", 0 },
	{ "63", "Operator 6 to 3", 0 },
	{ "64", "Operator 6 to 4", 0 },
	{ "65", "Operator 6 to 5", 0 },
	{ "66", "Operator 6 to 6", 0 },
	{ "E1A", "Operator 1 envelope Attack", 0 },
	{ "E1D", "Operator 1 envelope Decay", 0 },
	{ "E1S", "Operator 1 envelope Sustain", 255 },
	{ "E1R", "Operator 1 envelope Release", 24 },
	{ "E2A", "Operator 2 envelope Attack", 0 },
	{ "E2D", "Operator 2 envelope Decay", 0 },
	{ "E2S", "Operator 2 envelope Sustain", 255 },
	{ "E2R", "Operator 2 envelope Release", 24 },
	{ "E3A", "Operator 3 envelope Attack", 0 },
	{ "E3D", "Operator 3 envelope Decay", 0 },
	{ "E3S", "Operator 3 envelope Sustain", 255 },
	{ "E3R", "Operator 3 envelope Release", 24 },
	{ "E4A", "Operator 4 envelope Attack", 0 },
	{ "E4D", "Operator 4 envelope Decay", 0 },
	{ "E4S", "Operator 4 envelope Sustain", 255 },
	{ "E4R", "Operator 4 envelope Release", 24 },
	{ "E5A", "Operator 5 envelope Attack", 0 },
	{ "E5D", "Operator 5 envelope Decay", 0 },
	{ "E5S", "Operator 5 envelope Sustain", 255 },
	{ "E5R", "Operator 5 envelope Release", 24 },
	{ "E6A", "Operator 6 envelope Attack", 0 },
	{ "E6D", "Operator 6 envelope Decay", 0 },
	{ "E6S", "Operator 6 envelope Sustain", 255 },
	{ "E6R", "Operator 6 envelope Release", 24 },
	{ "R1", "Operator 1 phase reset", 1, 0, 1 },
	{ "R2", "Operator 2 phase reset", 1, 0, 1 },
	{ "R3", "Operator 3 phase reset", 1, 0, 1 },
	{ "R4", "Operator 4 phase reset", 1, 0, 1 },
	{ "R5", "Operator 5 phase reset", 1, 0, 1 },
	{ "R6", "Operator 6 phase reset", 1, 0, 1 },
	{ "1R1", "Operator 1 DX envelope rate 1", 99, 0, 99 },
	{ "1R2", "Operator 1 DX envelope rate 2", 99, 0, 99 },
	{ "1R3", "Operator 1 DX envelope rate 3", 99, 0, 99 },
	{ "1R4", "Operator 1 DX envelope rate 4", 99, 0, 99 },
	{ "1L1", "Operator 1 DX envelope level 1", 99, 0, 99 },
	{ "1L2", "Operator 1 DX envelope level 2", 99, 0, 99 },
	{ "1L3", "Operator 1 DX envelope level 3", 99, 0, 99 },
	{ "1L4", "Operator 1 DX envelope level 4", 0, 0, 99 },
	{ "2R1", "Operator 2 DX envelope rate 1", 99, 0, 99 },
	{ "2R2", "Operator 2 DX envelope rate 2", 99, 0, 99 },
	{ "2R3", "Operator 2 DX envelope rate 3", 99, 0, 99 },
	{ "2R4", "Operator 2 DX envelope rate 4", 99, 0, 99 },
	{ "2L1", "Operator 2 DX envelope level 1", 99, 0, 99 },
	{ "2L2", "Operator 2 DX envelope level 2", 99, 0, 99 },
	{ "2L3", "Operator 2 DX envelope level 3", 99, 0, 99 },
	{ "2L4", "Operator 2 DX envelope level 4", 0, 0, 99 },
	{ "3R1", "Operator 3 DX envelope rate 1", 99, 0, 99 },
	{ "3R2", "Operator 3 DX envelope rate 2", 99, 0, 99 },
	{ "3R3", "Operator 3 DX envelope rate 3", 99, 0, 99 },
	{ "3R4", "Operator 3 DX envelope rate 4", 99, 0, 99 },
	{ "3L1", "Operator 3 DX envelope level 1", 99, 0, 99 },
	{ "3L2", "Operator 3 DX envelope level 2", 99, 0, 99 },
	{ "3L3", "Operator 3 DX envelope level 3", 99, 0, 99 },
	{ "3L4", "Operator 3 DX envelope level 4", 0, 0, 99 },
	{ "4R1", "Operator 4 DX envelope rate 1", 99, 0, 99 },
	{ "4R2", "Operator 4 DX envelope rate 2", 99, 0, 99 },
	{ "4R3", "Operator 4 DX envelope rate 3", 99, 0, 99 },
	{ "4R4", "Operator 4 DX envelope rate 4", 99, 0, 99 },
	{ "4L1", "Operator 4 DX envelope level 1", 99, 0, 99 },
	{ "4L2", "Operator 4 DX envelope level 2", 99, 0, 99 },
	{ "4L3", "Operator 4 DX envelope level 3", 99, 0, 99 },
	{ "4L4", "Operator 4 DX envelope level 4", 0, 0, 99 },
	{ "5R1", "Operator 5 DX envelope rate 1", 99, 0, 99 },
	{ "5R2", "Operator 5 DX envelope rate 2", 99, 0, 99 },
	{ "5R3", "Operator 5 DX envelope rate 3", 99, 0, 99 },
	{ "5R4", "Operator 5 DX envelope rate 4", 99, 0, 99 },
	{ "5L1", "Operator 5 DX envelope level 1", 99, 0, 99 },
	{ "5L2", "Operator 5 DX envelope level 2", 99, 0, 99 },
	{ "5L3", "Operator 5 DX envelope level 3", 99, 0, 99 },
	{ "5L4", "Operator 5 DX envelope level 4", 0, 0, 99 },
	{ "6R1", "Operator 6 DX envelope rate 1", 99, 0, 99 },
	{ "6R2", "Operator 6 DX envelope rate 2", 99, 0, 99 },
	{ "6R3", "Operator 6 DX envelope rate 3", 99, 0, 99 },
	{ "6R4", "Operator 6 DX envelope rate 4", 99, 0, 99 },
	{ "6L1", "Operator 6 DX envelope level 1", 99, 0, 99 },
	{ "6L2", "Operator 6 DX envelope level 2", 99, 0, 99 },
	{ "6L3", "Operator 6 DX envelope level 3", 99, 0, 99 },
	{ "6L4", "Operator 6 DX envelope level 4", 0, 0, 99 },
	{ "DXM", "DX envelope and frequency mode", 0, 0, 1 },
	{ "1DC", "Operator 1 DX frequency coarse", 1, 0, 31 },
	{ "1DF", "Operator 1 DX frequency fine", 0, 0, 99 },
	{ "1DD", "Operator 1 DX frequency detune", 7, 0, 14 },
	{ "2DC", "Operator 2 DX frequency coarse", 1, 0, 31 },
	{ "2DF", "Operator 2 DX frequency fine", 0, 0, 99 },
	{ "2DD", "Operator 2 DX frequency detune", 7, 0, 14 },
	{ "3DC", "Operator 3 DX frequency coarse", 1, 0, 31 },
	{ "3DF", "Operator 3 DX frequency fine", 0, 0, 99 },
	{ "3DD", "Operator 3 DX frequency detune", 7, 0, 14 },
	{ "4DC", "Operator 4 DX frequency coarse", 1, 0, 31 },
	{ "4DF", "Operator 4 DX frequency fine", 0, 0, 99 },
	{ "4DD", "Operator 4 DX frequency detune", 7, 0, 14 },
	{ "5DC", "Operator 5 DX frequency coarse", 1, 0, 31 },
	{ "5DF", "Operator 5 DX frequency fine", 0, 0, 99 },
	{ "5DD", "Operator 5 DX frequency detune", 7, 0, 14 },
	{ "6DC", "Operator 6 DX frequency coarse", 1, 0, 31 },
	{ "6DF", "Operator 6 DX frequency fine", 0, 0, 99 },
	{ "6DD", "Operator 6 DX frequency detune", 7, 0, 14 },
	{ "HQ", "Modern FM (4x, curved depth, ratio 0=0.5, fixed 1+16x Hz)", 1, 0,
	    1 },
};

}

struct MatrixFM {
	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<MatrixFMVoice>();
	}
	static auto name() -> CL::FixedString<12> { return "MatrixFM"; }
	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(
		    InstrumentParameters::matrixfm,
		    sizeof(InstrumentParameters::matrixfm)
		        / sizeof(ParameterDefinition));
	}
	static auto waveform(u8 value) -> CL::String
	{
		constexpr char const *names[] {
			"SIN",
			"TRI",
			"SAW",
			"SQR",
			"PUL",
			"NOI",
		};
		return CL::String(names[value < 6 ? value : 0]);
	}

	static auto frequency_mode(u8 value) -> CL::String
	{
		return CL::String(value ? "FIX" : "RAT");
	}

	static auto on_off(u8 value) -> CL::String
	{
		return CL::String(value ? "ON" : "OFF");
	}

	static auto filter_name(u8 value) -> CL::String
	{
		constexpr char const *names[] { "LP", "HP", "BP", "NOT", "LHP", "OFF" };
		return CL::String(names[value < 6 ? value : 5]);
	}

	struct Algorithm {
		char const *edges;
		char const *carriers;
		char const *feedback;
	};

	static auto preset_name(u8 value) -> CL::String
	{
		if (!value)
			return CL::String("CUSTOM");
		if (value == 1)
			return CL::String("2OP FM");
		if (value == 2)
			return CL::String("2OP ADD");
		if (value <= 6)
			return CL::format("4OP {}", value - 2);
		if (value <= 38)
			return CL::format("DX7 {}", value - 6);
		return CL::String("PARALLEL");
	}

	static auto algorithm(u8 number) -> Algorithm
	{
		constexpr Algorithm dx7[] {
			{ "21655443", "13", "66" },
			{ "21655443", "13", "22" },
			{ "32216554", "14", "66" },
			{ "32216554", "14", "46" },
			{ "214365", "135", "66" },
			{ "214365", "135", "56" },
			{ "21435365", "13", "66" },
			{ "21435365", "13", "44" },
			{ "21435365", "13", "22" },
			{ "54643221", "14", "33" },
			{ "54643221", "14", "66" },
			{ "43536321", "13", "22" },
			{ "43536321", "13", "66" },
			{ "21546443", "13", "66" },
			{ "21546443", "13", "22" },
			{ "2131435165", "1", "66" },
			{ "2131435165", "1", "22" },
			{ "2131415465", "1", "33" },
			{ "32216465", "145", "66" },
			{ "31325464", "124", "33" },
			{ "31326465", "1245", "33" },
			{ "21636465", "1345", "66" },
			{ "326465", "1245", "66" },
			{ "636465", "12345", "66" },
			{ "6465", "12345", "66" },
			{ "325464", "124", "66" },
			{ "325464", "124", "33" },
			{ "214354", "136", "55" },
			{ "4365", "1235", "66" },
			{ "4354", "1236", "55" },
			{ "65", "12345", "66" },
			{ "", "123456", "66" },
		};
		constexpr Algorithm four[] {
			{ "433221", "1", "" },
			{ "2143", "13", "" },
			{ "213141", "1", "" },
			{ "43", "123", "" },
		};
		if (number == 1)
			return { "21", "1", "" };
		if (number == 2)
			return { "", "12", "" };
		if (number <= 6 && number >= 3)
			return four[number - 3];
		if (number <= 38 && number >= 7)
			return dx7[number - 7];
		return { "", "123456", "" };
	}

	static auto algorithm_count(u8 number) -> int
	{
		return number <= 2 ? 2 : number <= 6 ? 4 : 6;
	}

	static auto preset_route(Algorithm const &preset, int source, int dest)
	    -> u8
	{
		auto matches = [source, dest](char const *edge) {
			for (; edge[0] && edge[1]; edge += 2)
				if (edge[0] - '1' == source && edge[1] - '1' == dest)
					return true;
			return false;
		};
		if (matches(preset.feedback))
			return 32;
		return matches(preset.edges) ? 64 : 0;
	}

	static auto preset_carrier(Algorithm const &preset, int op) -> u8
	{
		for (auto const *carrier { preset.carriers }; *carrier; ++carrier)
			if (*carrier - '1' == op)
				return 255;
		return 0;
	}

	static void apply_preset(ParameterStore &p, u8 number)
	{
		if (!number || number > 39)
			return;
		auto const preset { algorithm(number) };
		p.set(0, static_cast<u8>(algorithm_count(number)));
		for (int source { }; source < MatrixFMVoice::operator_count; ++source) {
			p.set(MatrixFMVoice::operator_base
			        + source * MatrixFMVoice::operator_stride + 4,
			    preset_carrier(preset, source));
			for (int dest { }; dest < MatrixFMVoice::operator_count; ++dest)
				p.set(MatrixFMVoice::matrix_base
				        + source * MatrixFMVoice::operator_count + dest,
				    preset_route(preset, source, dest));
		}
	}

	static auto current_preset(InstrumentEditor const &editor, int count) -> u8
	{
		for (u8 number { 1 }; number <= 39; ++number) {
			if (algorithm_count(number) != count)
				continue;
			auto const preset { algorithm(number) };
			bool matches { true };
			for (int source { }; source < count; ++source) {
				matches &= editor.value(MatrixFMVoice::operator_base
				               + source * MatrixFMVoice::operator_stride + 4)
				    == preset_carrier(preset, source);
				for (int dest { }; dest < count; ++dest)
					matches
					    &= editor.value(MatrixFMVoice::matrix_base
					           + source * MatrixFMVoice::operator_count + dest)
					    == preset_route(preset, source, dest);
			}
			if (matches)
				return number;
		}
		return 0;
	}

	static auto compact_preset_name(u8 value) -> CL::String
	{
		if (!value)
			return CL::String("CUS");
		if (value == 1)
			return CL::String("FM2");
		if (value == 2)
			return CL::String("AD2");
		if (value <= 6)
			return CL::format("M{}", value - 2);
		if (value <= 38)
			return CL::format("D{}", value - 6);
		return CL::String("PAR");
	}

	static void edit(InstrumentEditor &editor)
	{
		auto const dx { editor.value(MatrixFMVoice::dx_mode_index) != 0 };
		int const count { CL::Math::clamp<int>(editor.value(0), 1, 6) };
		editor.tracker_parameter_automation();
		editor.tracker_fixed_grid();
		auto label = [&](int row, int column, CL::StringView text) {
			editor.tracker_label(row, column * 8, text);
		};
		auto field = [&](int row, int column, int character, int parameter,
		                 ParameterFormatter formatter = nullptr,
		                 EditorCellStyle style = EditorCellStyle::Normal) {
			editor.tracker_parameter(
			    row, column, character * 8, parameter, formatter, style);
		};
		constexpr char const *operators[] { "A", "B", "C", "D", "E", "F" };

		if (editor.tracker_page() == 0) {
			label(0, 0, "OPS");
			field(0, 0, 4, 0);
			label(0, 8, "ALG");
			editor.tracker_choice(0, 1, 12 * 8, current_preset(editor, count),
			    39, compact_preset_name, apply_preset);
			label(0, 17, "DX");
			field(0, 2, 20, MatrixFMVoice::dx_mode_index, on_off);
			label(0, 24, "HQ");
			field(0, 3, 27, MatrixFMVoice::quality_index, on_off);
			constexpr char const *labels[] { "WAVE", "MODE", "COARS", "FINE",
				"LEVEL", "OUT", "PHASE", "PULSE", "RESET" };
			constexpr int offsets[] { 0, 7, 1, 2, 3, 4, 5, 6, 0 };
			for (int op { }; op < 6; ++op) {
				int const x { 7 + op * 6 };
				label(1, x, operators[op]);
				for (int row { }; row < 9; ++row) {
					if (!op)
						label(row + 2, 0, labels[row]);
					int parameter { MatrixFMVoice::operator_base
						+ op * MatrixFMVoice::operator_stride + offsets[row] };
					if (dx && (row == 2 || row == 3))
						parameter = MatrixFMVoice::dx_frequency_base + op * 3
						    + row - 2;
					if (row == 8)
						parameter = MatrixFMVoice::reset_base + op;
					ParameterFormatter format { nullptr };
					if (row == 0)
						format = waveform;
					else if (row == 1)
						format = frequency_mode;
					else if (row == 8)
						format = on_off;
					field(row + 2, op, x, parameter, format);
				}
				if (dx)
					field(11, op, x,
					    MatrixFMVoice::dx_frequency_base + op * 3 + 2);
			}
			if (dx)
				label(11, 0, "DETUN");
			label(12, 0, "VOL");
			field(12, 0, 4, 1);
			label(12, 9, "PAN");
			field(12, 1, 13, 2);
			label(12, 18, "FLT");
			field(12, 2, 22, 3, filter_name);
			label(12, 28, "CUT");
			field(12, 3, 32, 4);
			label(12, 36, "RES");
			field(12, 4, 40, 5);
			label(13, 0, "DRY");
			field(13, 0, 4, 6);
			label(13, 9, "CHO");
			field(13, 1, 13, 7);
			label(13, 18, "DEL");
			field(13, 2, 22, 8);
			label(13, 28, "REV");
			field(13, 3, 32, 9);
			return;
		}

		label(0, 0, "ROUTING");
		label(0, 21, dx ? "DX ENVELOPES" : "ADSR ENVELOPES");
		label(1, 0, "S>D");
		for (int op { }; op < 6; ++op) {
			label(1, 3 + op * 3, operators[op]);
			label(1, 25 + op * 3, operators[op]);
			label(2 + op, 0, operators[op]);
			for (int dest { }; dest < 6; ++dest)
				field(2 + op, dest, 3 + dest * 3,
				    MatrixFMVoice::matrix_base + op * 6 + dest, nullptr,
				    op == dest ? EditorCellStyle::Feedback
				               : EditorCellStyle::Matrix);
		}
		constexpr char const *adsr[] { "ATK", "DEC", "SUS", "REL" };
		constexpr char const *dx_labels[] { "R1", "R2", "R3", "R4", "L1", "L2",
			"L3", "L4" };
		int const rows { dx ? 8 : 4 };
		for (int row { }; row < rows; ++row) {
			label(2 + row, 21, dx ? dx_labels[row] : adsr[row]);
			for (int op { }; op < 6; ++op) {
				int const parameter { dx
					    ? MatrixFMVoice::dx_envelope_base + op * 8 + row
					    : MatrixFMVoice::envelope_base + op * 4 + row };
				field(2 + row, op + 6, 25 + op * 3, parameter);
			}
		}
	}
};

}
