export module HexKit:MatrixFM;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :MatrixFMVoice;

export namespace HexKit {

namespace InstrumentParameters {
#define MATRIX_OPERATOR(n, carrier) \
	{ #n "W", "Operator " #n " Waveform", 0, 0, 5 }, \
	    { #n "C", "Operator " #n " Coarse", 1, 0, 255 }, \
	    { #n "F", "Operator " #n " Fine cents", 128, 0, 255 }, \
	    { #n "L", "Operator " #n " Level", 255, 0, 255 }, \
	    { #n "O", "Operator " #n " Carrier output", carrier, 0, 255 }, \
	    { #n "P", "Operator " #n " Phase offset", 0, 0, 255 }, \
	    { #n "D", "Operator " #n " Pulse width", 128, 0, 255 }, \
	    { #n "M", "Operator " #n " Fixed frequency mode", 0, 0, 1 },
#define MATRIX_ENVELOPE(n) \
	{ "E" #n "A", "Operator " #n " envelope Attack", 0 }, \
	    { "E" #n "D", "Operator " #n " envelope Decay", 0 }, \
	    { "E" #n "S", "Operator " #n " envelope Sustain", 255 }, \
	    { "E" #n "R", "Operator " #n " envelope Release", 24 },
#define MATRIX_DX_ENVELOPE(n) \
	{ #n "R1", "Operator " #n " DX envelope rate 1", 99, 0, 99 }, \
	    { #n "R2", "Operator " #n " DX envelope rate 2", 99, 0, 99 }, \
	    { #n "R3", "Operator " #n " DX envelope rate 3", 99, 0, 99 }, \
	    { #n "R4", "Operator " #n " DX envelope rate 4", 99, 0, 99 }, \
	    { #n "L1", "Operator " #n " DX envelope level 1", 99, 0, 99 }, \
	    { #n "L2", "Operator " #n " DX envelope level 2", 99, 0, 99 }, \
	    { #n "L3", "Operator " #n " DX envelope level 3", 99, 0, 99 }, \
	    { #n "L4", "Operator " #n " DX envelope level 4", 0, 0, 99 },
#define MATRIX_DX_FREQUENCY(n) \
	{ #n "DC", "Operator " #n " DX frequency coarse", 1, 0, 31 }, \
	    { #n "DF", "Operator " #n " DX frequency fine", 0, 0, 99 }, \
	    { #n "DD", "Operator " #n " DX frequency detune", 7, 0, 14 },
#define MATRIX_ROUTE(source, dest, value) \
	{ #source #dest, "Operator " #source " to " #dest, value },
#define MATRIX_ROUTES(n, first) \
	MATRIX_ROUTE(n, 1, first) \
	MATRIX_ROUTE(n, 2, 0) \
	MATRIX_ROUTE(n, 3, 0) \
	MATRIX_ROUTE(n, 4, 0) MATRIX_ROUTE(n, 5, 0) MATRIX_ROUTE(n, 6, 0)
#define MATRIX_RESET(n) { "R" #n, "Operator " #n " phase reset", 1, 0, 1 },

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
	MATRIX_OPERATOR(1, 255) MATRIX_OPERATOR(2, 0) MATRIX_OPERATOR(
	    3, 0) MATRIX_OPERATOR(4, 0) MATRIX_OPERATOR(5, 0) MATRIX_OPERATOR(6,
	    0) MATRIX_ROUTES(1, 0) MATRIX_ROUTES(2, 64) MATRIX_ROUTES(3,
	    0) MATRIX_ROUTES(4, 0) MATRIX_ROUTES(5, 0) MATRIX_ROUTES(6,
	    0) MATRIX_ENVELOPE(1) MATRIX_ENVELOPE(2) MATRIX_ENVELOPE(3)
	    MATRIX_ENVELOPE(4) MATRIX_ENVELOPE(5) MATRIX_ENVELOPE(6) MATRIX_RESET(1)
	        MATRIX_RESET(2) MATRIX_RESET(3) MATRIX_RESET(4) MATRIX_RESET(5)
	            MATRIX_RESET(6) MATRIX_DX_ENVELOPE(1) MATRIX_DX_ENVELOPE(2)
	                MATRIX_DX_ENVELOPE(3) MATRIX_DX_ENVELOPE(4)
	                    MATRIX_DX_ENVELOPE(5) MATRIX_DX_ENVELOPE(6) {
	                        "DXM", "DX envelope and frequency mode", 0, 0, 1 },
	MATRIX_DX_FREQUENCY(1) MATRIX_DX_FREQUENCY(2) MATRIX_DX_FREQUENCY(3)
	    MATRIX_DX_FREQUENCY(4) MATRIX_DX_FREQUENCY(5) MATRIX_DX_FREQUENCY(6) {
	        "HQ", "Modern FM (4x, curved depth, ratio 0=0.5, fixed 1+16x Hz)",
	        1, 0, 1 },
};

#undef MATRIX_OPERATOR
#undef MATRIX_ENVELOPE
#undef MATRIX_DX_ENVELOPE
#undef MATRIX_DX_FREQUENCY
#undef MATRIX_ROUTE
#undef MATRIX_ROUTES
#undef MATRIX_RESET

}

struct MatrixFM {
	static void configure_type(InstrumentType &type)
	{
		type.hide_sidebar = true;
		type.paged_editor = true;
		type.parameter_effects = true;
		type.presets = { .names = &matrix_preset_names,
			.configure = &configure_matrix_preset,
			.marker = ".factory-v5",
			.old_count = 10,
			.upgrade_expanded = true };
		type.load_legacy_parameters
		    = [](usize count, ParameterStore &parameters) {
			      if (count != 94 && count != 124
			          && count != MatrixFMVoice::quality_index)
				      return false;
			      parameters.set(MatrixFMVoice::quality_index, 0);
			      return true;
		      };
	}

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
