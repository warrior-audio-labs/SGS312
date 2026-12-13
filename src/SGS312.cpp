#include "plugin.hpp"
#include "BandpassFilter.hpp"
#include <algorithm>
#include <cmath>
#include <functional>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

struct Band312 {
	float levelA = 1.f;
	float levelB = 1.f;
	float decayPos = 0.5f; // log position, 1 ms..10 s (100 ms default)
	float cvAtten = 1.f;
};

struct SGS312 : Module {
	enum ParamId {
		MORPH_AMT, MORPH_ATTEN, TRANSFER, FREEZE, PREEMPH,
		BAND_SEL, LEVEL_A, LEVEL_B, DECAY, BAND_ATTEN,
		PARAMS_LEN
	};
	enum InputId { MORPH_CV_IN, FREEZE_CV_IN, ALL_IN, ODD_IN, EVEN_IN, BAND_CV_IN, INPUTS_LEN };
	enum OutputId { ALL_OUT, ODD_OUT, EVEN_OUT, ENV_OUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	Band312 bands[16];
	BandpassFilter filters[16];
	float envVal[16] = {};
	float centres[16] = {};
	float tilts[16] = {};
	int lastBandSel = -1;
	bool prevFreezeActive = false;
	bool frozen = false;
	int envFollowSource = 0; // 0 selected, 1 odd mean, 2 even mean
	float morphEff = 0.f;

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	int selectedBand() { return intParam(BAND_SEL, 0, 15); }

	static float centreFreq(int i) {
		float t = (float)i / 15.f;
		return 50.f * std::pow(250.f, std::pow(t, 1.15f));
	}

	struct BandSelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int b = clamp((int)std::round(sanitizef(getValue())), 0, 15);
			return string::f("Band %d, %.3g Hz", b + 1, (double)SGS312::centreFreq(b));
		}
	};

	struct DecayQuantity : ParamQuantity {
		float baseSec() {
			float v = clamp01(sanitizef(getValue()));
			return 0.001f * std::pow(10000.f, v);
		}
		std::string getDisplayValueString() override {
			float t = baseSec();
			if (t < 1.f)
				return string::f("%.3g ms", (double)(t * 1000.f));
			return string::f("%.3g s", (double)t);
		}
		float getDisplayValue() override { return baseSec(); }
		void setDisplayValue(float sec) override {
			float s = clampf(sanitizef(sec), 0.001f, 10.f);
			setValue(clampf(std::log(s / 0.001f) / std::log(10000.f), 0.f, 1.f));
		}
	};

	struct MorphQuantity : ParamQuantity {
		float eff() {
			auto* m = dynamic_cast<SGS312*>(module);
			if (m && m->inputs[MORPH_CV_IN].isConnected())
				return m->morphEff;
			return clamp01(sanitizef(getValue()));
		}
		std::string getDisplayValueString() override {
			return string::f("%d%%", (int)std::round(clamp01(sanitizef(eff())) * 100.f));
		}
		float getDisplayValue() override { return clamp01(sanitizef(eff())); }
		void setDisplayValue(float v) override { setValue(clamp01(sanitizef(v))); }
	};

	void syncBandEditor() {
		int b = selectedBand();
		params[LEVEL_A].setValue(bands[b].levelA);
		params[LEVEL_B].setValue(bands[b].levelB);
		params[DECAY].setValue(bands[b].decayPos);
		params[BAND_ATTEN].setValue(bands[b].cvAtten);
		lastBandSel = b;
	}
	void applyBandEditor() {
		int b = selectedBand();
		bands[b].levelA = clamp01(sanitizef(params[LEVEL_A].getValue()));
		bands[b].levelB = clamp01(sanitizef(params[LEVEL_B].getValue()));
		bands[b].decayPos = clamp01(sanitizef(params[DECAY].getValue()));
		bands[b].cvAtten = clampf(sanitizef(params[BAND_ATTEN].getValue()), -1.f, 1.f);
	}
	void resetBands() {
		for (auto& bd : bands)
			bd = Band312();
	}

	SGS312() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 16; i++) {
			centres[i] = centreFreq(i);
			float tilt = 2.f * (std::log2(centres[i] / 50.f) / std::log2(250.f)) - 1.f;
			tilts[i] = clampf(tilt, -1.f, 1.f);
		}
		resetBands();

		configParam<MorphQuantity>(MORPH_AMT, 0.f, 1.f, 0.f, "Morph amount");
		configParam(MORPH_ATTEN, -1.f, 1.f, 1.f, "Morph CV attenuverter", "%", -100.f, 100.f);
		configSwitch(TRANSFER, 0.f, 1.f, 0.f, "Spectrum transfer", {"Off", "On"});
		configSwitch(FREEZE, 0.f, 1.f, 0.f, "Freeze", {"Off", "On"});
		configParam(PREEMPH, -12.f, 12.f, 0.f, "Pre-emphasis", " dB");
		paramQuantities[TRANSFER]->randomizeEnabled = false;
		paramQuantities[FREEZE]->randomizeEnabled = false;

		configParam<BandSelQuantity>(BAND_SEL, 0.f, 15.f, 0.f, "Band selector");
		getParamQuantity(BAND_SEL)->snapEnabled = true;
		paramQuantities[BAND_SEL]->randomizeEnabled = false;
		configParam(LEVEL_A, 0.f, 1.f, 1.f, "Level A", "%", 0.f, 100.f);
		configParam(LEVEL_B, 0.f, 1.f, 1.f, "Level B", "%", 0.f, 100.f);
		configParam<DecayQuantity>(DECAY, 0.f, 1.f, 0.5f, "Decay time");
		configParam(BAND_ATTEN, -1.f, 1.f, 1.f, "Band CV attenuverter", "%", -100.f, 100.f);
		paramQuantities[LEVEL_A]->randomizeEnabled = false;
		paramQuantities[LEVEL_B]->randomizeEnabled = false;
		paramQuantities[DECAY]->randomizeEnabled = false;
		paramQuantities[BAND_ATTEN]->randomizeEnabled = false;

		configInput(ALL_IN, "All input");
		configInput(ODD_IN, "Odd input");
		configInput(EVEN_IN, "Even input");
		configInput(BAND_CV_IN, "Band CV input (selected band)");
		configInput(FREEZE_CV_IN, "Freeze CV input");
		configOutput(ALL_OUT, "All output");
		configOutput(ODD_OUT, "Odd output");
		configOutput(EVEN_OUT, "Even output");
		configOutput(ENV_OUT, "Envelope follower output");

		syncBandEditor();
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		resetBands();
		for (auto& f : filters)
			f.reset();
		for (float& v : envVal)
			v = 0.f;
		prevFreezeActive = false;
		frozen = false;
		envFollowSource = 0;
		morphEff = 0.f;
		lastBandSel = -1;
		syncBandEditor();
	}

	void process(const ProcessArgs& args) override {
		float dt = sanitizef(args.sampleTime);
		if (dt < 0.f)
			dt = 0.f;
		float sr = (dt > 0.f) ? 1.f / dt : 48000.f;

		if (selectedBand() != lastBandSel)
			syncBandEditor();
		else
			applyBandEditor();
		int sel = selectedBand();

		float morphPos = clamp01(sanitizef(params[MORPH_AMT].getValue()));
		if (inputs[MORPH_CV_IN].isConnected()) {
			float att = clampf(sanitizef(params[MORPH_ATTEN].getValue()), -1.f, 1.f);
			morphPos = clamp01(morphPos + att * clampf(sanitizef(inputs[MORPH_CV_IN].getVoltage()), -10.f, 10.f) / 10.f);
		}
		morphEff = morphPos;

		bool freezeOn = sanitizef(params[FREEZE].getValue()) > 0.5f || sanitizef(inputs[FREEZE_CV_IN].getVoltage()) >= 1.f;
		if (freezeOn && !prevFreezeActive)
			frozen = true;
		if (!freezeOn)
			frozen = false;
		prevFreezeActive = freezeOn;

		bool transferOn = sanitizef(params[TRANSFER].getValue()) > 0.5f;
		float preDb = clampf(sanitizef(params[PREEMPH].getValue()), -12.f, 12.f);
		float allIn = inputs[ALL_IN].isConnected() ? clampf(sanitizef(inputs[ALL_IN].getVoltage()), -10.f, 10.f) : 0.f;
		float oddIn = inputs[ODD_IN].isConnected() ? clampf(sanitizef(inputs[ODD_IN].getVoltage()), -10.f, 10.f) : 0.f;
		float evenIn = inputs[EVEN_IN].isConnected() ? clampf(sanitizef(inputs[EVEN_IN].getVoltage()), -10.f, 10.f) : 0.f;
		float bandCv = inputs[BAND_CV_IN].isConnected() ? clampf(sanitizef(inputs[BAND_CV_IN].getVoltage()), -10.f, 10.f) : 0.f;

		float sumAll = 0.f, sumOdd = 0.f, sumEven = 0.f;
		float followerVal[16];
		float filtOuts[16];
		for (int i = 0; i < 16; i++) {
			float in = allIn + ((i % 2 == 0) ? oddIn : evenIn);
			float filtOut = filters[i].process(in, centres[i], 2.f, sr);
			filtOuts[i] = filtOut;
			if (!frozen) {
				float decaySec = 0.001f * std::pow(10000.f, bands[i].decayPos);
				float target = std::fabs(filtOut);
				if (target > envVal[i])
					envVal[i] = target;
				else {
					float coeff = 1.f - std::exp(-dt / decaySec);
					envVal[i] += coeff * (target - envVal[i]);
				}
			}
			followerVal[i] = envVal[i];
		}
		for (int i = 0; i < 16; i++) {
			float filtOut = filtOuts[i];
			float level;
			if (transferOn) {
				int src = (i % 2 == 0) ? std::min(i + 1, 15) : std::max(i - 1, 0);
				level = clamp01(followerVal[src] / 10.f);
			} else {
				float manual = (1.f - morphPos) * bands[i].levelA + morphPos * bands[i].levelB;
				if (i == sel && inputs[BAND_CV_IN].isConnected())
					manual += bands[i].cvAtten * bandCv / 10.f;
				level = clamp01(manual);
			}
			float tiltGain = std::pow(10.f, (preDb * tilts[i]) / 20.f);
			level = clampf(level * tiltGain, 0.f, 4.f);
			float bandOut = filtOut * level;
			sumAll += bandOut;
			if (i % 2 == 0)
				sumOdd += bandOut;
			else
				sumEven += bandOut;
		}
		outputs[ALL_OUT].setVoltage(clampf(sumAll, -10.f, 10.f));
		outputs[ODD_OUT].setVoltage(clampf(sumOdd, -10.f, 10.f));
		outputs[EVEN_OUT].setVoltage(clampf(sumEven, -10.f, 10.f));

		float envOutV;
		if (envFollowSource == 1) {
			float s = 0.f;
			for (int i = 0; i < 16; i += 2) s += envVal[i];
			envOutV = s / 8.f;
		} else if (envFollowSource == 2) {
			float s = 0.f;
			for (int i = 1; i < 16; i += 2) s += envVal[i];
			envOutV = s / 8.f;
		} else {
			envOutV = envVal[sel];
		}
		outputs[ENV_OUT].setVoltage(clampf(envOutV, 0.f, 10.f));
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_t* bandsJ = json_array();
		for (int i = 0; i < 16; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "levelA", json_real(bands[i].levelA));
			json_object_set_new(o, "levelB", json_real(bands[i].levelB));
			json_object_set_new(o, "decayPos", json_real(bands[i].decayPos));
			json_object_set_new(o, "cvAtten", json_real(bands[i].cvAtten));
			json_array_append_new(bandsJ, o);
		}
		json_object_set_new(rootJ, "bands", bandsJ);
		json_object_set_new(rootJ, "envFollowSource", json_integer(envFollowSource));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* bandsJ = json_object_get(rootJ, "bands");
		if (bandsJ && json_is_array(bandsJ)) {
			size_t n = std::min((size_t)16, json_array_size(bandsJ));
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(bandsJ, i);
				if (!o || !json_is_object(o))
					continue;
				Band312& b = bands[i];
				json_t* v;
				v = json_object_get(o, "levelA"); if (v && (json_is_real(v) || json_is_integer(v))) b.levelA = clamp01((float)json_number_value(v));
				v = json_object_get(o, "levelB"); if (v && (json_is_real(v) || json_is_integer(v))) b.levelB = clamp01((float)json_number_value(v));
				v = json_object_get(o, "decayPos"); if (v && (json_is_real(v) || json_is_integer(v))) b.decayPos = clamp01((float)json_number_value(v));
				v = json_object_get(o, "cvAtten"); if (v && (json_is_real(v) || json_is_integer(v))) b.cvAtten = clampf((float)json_number_value(v), -1.f, 1.f);
			}
		}
		json_t* es = json_object_get(rootJ, "envFollowSource");
		if (es && json_is_integer(es))
			envFollowSource = clamp((int)json_integer_value(es), 0, 2);
		lastBandSel = -1;
		syncBandEditor();
	}

	void onRandomize(const Module::RandomizeEvent& e) override {
		for (auto& b : bands) {
			b.levelA = clamp01(random::uniform());
			b.levelB = clamp01(random::uniform());
			b.decayPos = clamp01(random::uniform());
		}
		Module::onRandomize(e);
		lastBandSel = -1;
		syncBandEditor();
	}
};

struct SGS312Widget : ModuleWidget {
	SGS312Widget(SGS312* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SGS312.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Globals (locked tab order).
		addParam(createParamCentered<RoundBlackKnob>(Vec(60.f, 56.f), module, SGS312::MORPH_AMT));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 56.f), module, SGS312::MORPH_CV_IN));
		addParam(createParamCentered<RoundBlackKnob>(Vec(220.f, 56.f), module, SGS312::MORPH_ATTEN));
		addParam(createParamCentered<CKSS>(Vec(300.f, 56.f), module, SGS312::TRANSFER));
		addParam(createParamCentered<CKSS>(Vec(365.f, 56.f), module, SGS312::FREEZE));
		addInput(createInputCentered<PJ301MPort>(Vec(60.f, 104.f), module, SGS312::FREEZE_CV_IN));
		addParam(createParamCentered<RoundBlackKnob>(Vec(140.f, 104.f), module, SGS312::PREEMPH));

		// Band editor.
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(60.f, 170.f), module, SGS312::BAND_SEL));
		addParam(createParamCentered<RoundBlackKnob>(Vec(140.f, 170.f), module, SGS312::LEVEL_A));
		addParam(createParamCentered<RoundBlackKnob>(Vec(220.f, 170.f), module, SGS312::LEVEL_B));
		addParam(createParamCentered<RoundBlackKnob>(Vec(300.f, 170.f), module, SGS312::DECAY));
		addParam(createParamCentered<RoundBlackKnob>(Vec(365.f, 170.f), module, SGS312::BAND_ATTEN));
		addInput(createInputCentered<PJ301MPort>(Vec(365.f, 222.f), module, SGS312::BAND_CV_IN));

		// Inputs then outputs.
		addInput(createInputCentered<PJ301MPort>(Vec(60.f, 292.f), module, SGS312::ALL_IN));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 292.f), module, SGS312::ODD_IN));
		addInput(createInputCentered<PJ301MPort>(Vec(220.f, 292.f), module, SGS312::EVEN_IN));
		addOutput(createOutputCentered<PJ301MPort>(Vec(60.f, 340.f), module, SGS312::ALL_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(140.f, 340.f), module, SGS312::ODD_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(220.f, 340.f), module, SGS312::EVEN_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(300.f, 340.f), module, SGS312::ENV_OUT));
	}

	void appendContextMenu(Menu* menu) override {
		SGS312* m = dynamic_cast<SGS312*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Envelope follower output"));
		struct Item { const char* label; int value; };
		const Item items[3] = {{"Selected band", 0}, {"Odd sum", 1}, {"Even sum", 2}};
		for (auto& it : items) {
			int v = it.value;
			menu->addChild(createCheckMenuItem(it.label, "", [=]() { return m->envFollowSource == v; }, [=]() {
				json_t* oldJ = m->toJson();
				m->envFollowSource = v;
				history::ModuleChange* h = new history::ModuleChange;
				h->name = "change envelope follower source";
				h->moduleId = m->id;
				h->oldModuleJ = oldJ;
				h->newModuleJ = m->toJson();
				APP->history->push(h);
			}));
		}
	}
};

Model* modelSGS312 = createModel<SGS312, SGS312Widget>("SGS312");
