#pragma once
#include <algorithm>
#include <cmath>

// Rack-free RBJ constant-peak-gain bandpass filter (Direct Form II
// transposed). Used by SGS 306 (and shared by design with SGS 311/312).
// Centre is clamped to 10 Hz..0.45*sampleRate for coefficient safety;
// Q is clamped to 0.5..20 by callers/design and re-clamped here.

struct BandpassFilter {
	float s1 = 0.f;
	float s2 = 0.f;

	void reset() {
		s1 = 0.f;
		s2 = 0.f;
	}

	float process(float x, float freqHz, float q, float sampleRate) {
		if (!std::isfinite(x))
			x = 0.f;
		if (!std::isfinite(freqHz))
			freqHz = 1000.f;
		if (!std::isfinite(q))
			q = 1.f;
		if (!std::isfinite(sampleRate) || sampleRate <= 0.f)
			sampleRate = 48000.f;
		float f = freqHz;
		float fMax = 0.45f * sampleRate;
		f = f < 10.f ? 10.f : (f > fMax ? fMax : f);
		q = q < 0.5f ? 0.5f : (q > 20.f ? 20.f : q);
		float w = 2.f * (float)M_PI * f / sampleRate;
		float alpha = std::sin(w) / (2.f * q);
		float cosw = std::cos(w);
		float a0 = 1.f + alpha;
		float b0 = alpha / a0;
		float b1 = 0.f;
		float b2 = -alpha / a0;
		float a1 = (-2.f * cosw) / a0;
		float a2 = (1.f - alpha) / a0;
		float y = b0 * x + s1;
		s1 = b1 * x - a1 * y + s2;
		s2 = b2 * x - a2 * y;
		if (!std::isfinite(y))
			return 0.f;
		return y;
	}
};
