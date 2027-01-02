export module HexKit:InstrumentTypes;

import CommonLib;
import :Sample;

export namespace HexKit {

inline constexpr int ticks_per_row { 6 };
inline constexpr int ticks_per_beat { 24 };

using ParameterFormatter = CL::String (*)(u8);

inline auto format_decimal(u8 value) -> CL::String
{
	return CL::format("{}", value);
}

struct ParameterDefinition {
	CL::FixedString<3> short_name;
	CL::StringView name;
	u8 default_value { };
	u8 min { };
	u8 max { 255 };
	ParameterFormatter format { format_decimal };
};

class ParameterSchema {
public:
	ParameterSchema() = default;
	ParameterSchema(ParameterSchema const &) = delete;
	auto operator=(ParameterSchema const &) -> ParameterSchema & = delete;

	auto register_byte(CL::StringView short_name, CL::StringView name,
	    u8 default_value = 0, u8 min = 0, u8 max = 255,
	    ParameterFormatter formatter = format_decimal) -> bool
	{
		if (m_frozen || short_name.is_empty() || short_name.size() > 3
		    || min > default_value || default_value > max || !formatter)
			return false;

		for (usize i { 0 }; i < short_name.size(); ++i) {
			char c { short_name.data()[i] };
			if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
				return false;
		}

		for (auto const &definition : m_definitions.iter())
			if (definition.short_name.view() == short_name)
				return false;
		m_names.push(CL::String(name));
		m_definitions.push(ParameterDefinition { CL::FixedString<3>(short_name),
		    m_names.last().view(), default_value, min, max, formatter });

		return true;
	}

	auto definitions() -> CL::Span<ParameterDefinition const>
	{
		m_frozen = true;

		return CL::Span<ParameterDefinition const>(
		    m_definitions.data(), m_definitions.size());
	}

private:
	bool m_frozen { };
	CL::ArrayList<CL::String> m_names;
	CL::ArrayList<ParameterDefinition> m_definitions;
};

class ParameterStore {
public:
	void reset(CL::Span<ParameterDefinition const> definitions)
	{
		m_definitions = definitions;
		++m_revision;
		m_values.clear();
		(void)m_values.reserve(definitions.size());

		for (auto const &definition : definitions.iter()) {
			if (definition.min > definition.default_value
			    || definition.default_value > definition.max
			    || !definition.format)
				CL::panic("Invalid parameter definition");
			m_values.push(definition.default_value);
		}
	}

	auto size() const -> usize { return m_values.size(); }

	auto definition(usize index) const -> ParameterDefinition const &
	{
		return m_definitions[index];
	}

	auto get(usize index) const -> u8 { return m_values[index]; }

	void set(usize index, u8 value)
	{
		auto const &definition { m_definitions[index] };
		auto const next { CL::Math::clamp(
			value, definition.min, definition.max) };
		if (m_values[index] != next) {
			m_values[index] = next;
			++m_revision;
		}
	}

	void reset_value(usize index)
	{
		set(index, definition(index).default_value);
	}

	auto revision() const -> u64 { return m_revision; }

private:
	CL::Span<ParameterDefinition const> m_definitions;
	CL::ArrayList<u8> m_values;
	u64 m_revision { };
};

struct MidiNote {
	MidiNote() = default;

	static auto from_int(int value) -> CL::Option<MidiNote>
	{
		if (value < 0 || value > 127)
			return { };

		return CL::Option<MidiNote> { MidiNote { static_cast<u8>(value) } };
	}

	auto value() const -> u8 { return m_value; }

private:
	explicit MidiNote(u8 value)
	    : m_value { value }
	{
	}
	u8 m_value { };
};

enum class FilterMode : u8 {
	Lowpass,
	Highpass,
	Bandpass,
	Bandstop,
	LowpassHighpass,
	Bypass,
};

inline auto filter_mode_from_parameter(u8 value) -> FilterMode
{
	switch (value) {
	case 1:
		return FilterMode::Highpass;
	case 2:
		return FilterMode::Bandpass;
	case 3:
		return FilterMode::Bandstop;
	case 4:
		return FilterMode::LowpassHighpass;
	case 5:
		return FilterMode::Bypass;
	default:
		return FilterMode::Lowpass;
	}
}

struct InstrumentFrame {
	float left { }, right { };
	FilterMode filter { FilterMode::Lowpass };
	u8 cutoff { 255 }, resonance { };
	u8 dry { 255 }, chorus { }, delay { }, reverb { };
};

inline constexpr u8 instrument_parameter_modulation_base { 11 };
inline constexpr u8 instrument_parameter_modulation_limit { 202 };

inline constexpr usize instrument_modulation_slots { 4 };

struct ParameterModulation {
	u8 target { 255 };
	float amount { };
};

using ParameterModulations
    = CL::Array<ParameterModulation, instrument_modulation_slots>;

struct InstrumentVoice {
	virtual ~InstrumentVoice() = default;

	// Preparation runs outside rendering. The remaining operations must not
	// allocate or free memory while the audio engine renders a buffer.
	virtual void reset() = 0;
	virtual void begin_sample_preparation() { }
	virtual auto prepare_sample(SampleData const &, usize) -> bool
	{
		return true;
	}
	virtual void end_sample_preparation() { }
	// Sample-backed voices borrow this object until reset or the next trigger.
	virtual auto trigger(ParameterStore const &, SampleData const &sample,
	    MidiNote note, u32 rate) -> bool = 0;
	virtual void set_note(ParameterStore const &, MidiNote, u32) = 0;
	virtual void set_pitch(ParameterStore const &p, double pitch, u32 rate)
	{
		if (auto note { MidiNote::from_int(int(pitch + .5)) }; note)
			set_note(p, *note, rate);
	}
	// Returns true when the voice will render its own release tail.
	virtual auto release() -> bool { return false; }
	virtual void set_parameter_modulation(ParameterModulations const &) { }
	virtual void set_parameter_automation(u8, u8) { }
	virtual auto needs_fast_gain(ParameterStore const &) const -> bool
	{
		return false;
	}
	virtual auto render(ParameterStore const &, u32 rate, InstrumentFrame &)
	    -> bool = 0;
};

enum class EditorCellStyle { Normal, Matrix, Feedback };

struct InstrumentEditor {
	virtual ~InstrumentEditor() = default;
	virtual void parameter_header(usize index) = 0;
	virtual void sample_file_header() = 0;
	virtual void parameter_columns(usize first) = 0;
	virtual void tracker_label(int row, int x, CL::StringView text) = 0;
	virtual void tracker_region(int first_row, int last_row) = 0;
	virtual void tracker_parameter_automation() = 0;
	virtual auto tracker_page() const -> int { return 0; }
	virtual void tracker_fixed_grid() { }
	virtual void tracker_parameter(int row, int column, int x, usize index,
	    ParameterFormatter formatter = nullptr,
	    EditorCellStyle style = EditorCellStyle::Normal) = 0;
	virtual void tracker_choice(int row, int column, int x, u8 value,
	    u8 maximum, ParameterFormatter formatter,
	    void (*apply)(ParameterStore &, u8)) = 0;

	// Generic column layouts may add custom drawing in a second pass.
	virtual auto drawing() const -> bool = 0;
	virtual auto value(usize index) const -> u8 = 0;
	virtual void text(CL::StringView text, float x, float y) = 0;
	virtual void bar(u8 value, u8 min, u8 max, float x, float y, float width)
	    = 0;
};

struct InstrumentImport {
	CL::StringView title, extension, description;
	unsigned max_index { };
	bool (*load)(
	    CL::PathView, unsigned, ParameterStore &, CL::FixedString<12> &) { };
};

struct Instrument;

struct FactoryPresets {
	CL::Span<CL::StringView const> (*names)() { };
	void (*configure)(Instrument &, usize) { };
	CL::StringView marker;
	usize old_count { };
	bool upgrade_expanded { };
};

auto matrix_preset_names() -> CL::Span<CL::StringView const>;
auto wave_preset_names() -> CL::Span<CL::StringView const>;
auto prism_preset_names() -> CL::Span<CL::StringView const>;
void configure_matrix_preset(Instrument &, usize);
void configure_wave_preset(Instrument &, usize);
void configure_prism_preset(Instrument &, usize);

enum class SampleFormat { Wav, SoundFont };

struct InstrumentType {
	CL::FixedString<12> name;
	CL::Span<ParameterDefinition const> parameters;
	void (*edit)(InstrumentEditor &);
	CL::Box<InstrumentVoice> (*create_voice)();
	InstrumentImport importer { };

	bool hide_sidebar { };
	bool paged_editor { };
	bool parameter_effects { };
	bool soundfont_programs { };
	SampleFormat sample_format { SampleFormat::Wav };
	bool (*load_sample)(CL::PathView, SampleData &) { &load_wav };
	CL::StringView sample_title { "Select WAV" };
	CL::StringView sample_extension { ".wav" };
	bool (*load_legacy_parameters)(usize, ParameterStore &) { };
	FactoryPresets presets { };
};

class InstrumentRegistry {
public:
	auto register_type(InstrumentType type) -> usize
	{
		m_types.push(type);

		return m_types.size() - 1;
	}

	template<typename T>
	requires requires(InstrumentEditor &editor) {
		{ T::name() } -> CL::SameAs<CL::FixedString<12>>;
		{ T::parameters() } -> CL::SameAs<CL::Span<ParameterDefinition const>>;
		T::edit(editor);
		{ T::create_voice() } -> CL::SameAs<CL::Box<InstrumentVoice>>;
	} auto register_type() -> usize
	{
		InstrumentType type { T::name(), T::parameters(), &T::edit,
			&T::create_voice };
		if constexpr (requires { T::configure_type(type); })
			T::configure_type(type);
		return register_type(type);
	}

	auto operator[](usize index) -> InstrumentType & { return m_types[index]; }

	void set_importer(usize index, InstrumentImport importer)
	{
		m_types[index].importer = importer;
	}

	auto size() const -> usize { return m_types.size(); }

	auto operator[](usize index) const -> InstrumentType const &
	{
		return m_types[index];
	}

private:
	CL::ArrayList<InstrumentType> m_types;
};

}
