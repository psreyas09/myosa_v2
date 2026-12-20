/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Dual-Rate Fast Fourier Transform (64-pt Fast + 256-pt Fine)
 * File: fft_analyzer.cpp
 */

#include "fft_analyzer.h"

StructuralFFTAnalyzer::StructuralFFTAnalyzer()
    : _sampleIndex(0), _sampleCount(0) {
    for (int i = 0; i < FFT_FAST_N; i++) {
        _windowFast[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * (float)i / (float)(FFT_FAST_N - 1)));
    }
    for (int i = 0; i < FFT_N; i++) {
        _windowFine[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * (float)i / (float)(FFT_N - 1)));
        _sampleBufX[i] = 0.0f;
        _sampleBufY[i] = 0.0f;
        _sampleBufZ[i] = 0.0f;
        _workReal[i] = 0.0f;
        _workImag[i] = 0.0f;
    }
}

void StructuralFFTAnalyzer::reset() {
    _sampleIndex = 0;
    _sampleCount = 0;
    for (int i = 0; i < FFT_N; i++) {
        _sampleBufX[i] = 0.0f;
        _sampleBufY[i] = 0.0f;
        _sampleBufZ[i] = 0.0f;
    }
}

void StructuralFFTAnalyzer::addSample(float sample) {
    addSample3D(sample, 0.0f, 0.0f);
}

void StructuralFFTAnalyzer::addSample3D(float dx, float dy, float dz) {
    _sampleBufX[_sampleIndex] = dx;
    _sampleBufY[_sampleIndex] = dy;
    _sampleBufZ[_sampleIndex] = dz;
    _sampleIndex = (_sampleIndex + 1) % FFT_N;
    if (_sampleCount < FFT_N) {
        _sampleCount++;
    }
}

bool StructuralFFTAnalyzer::isReady() const {
    return _sampleCount >= FFT_FAST_N;
}

bool StructuralFFTAnalyzer::isFineReady() const {
    return _sampleCount >= FFT_N;
}

void StructuralFFTAnalyzer::radix2FFT(uint16_t n) {
    int j = 0;
    for (int i = 0; i < n - 1; i++) {
        if (i < j) {
            float tempR = _workReal[i];
            float tempI = _workImag[i];
            _workReal[i] = _workReal[j];
            _workImag[i] = _workImag[j];
            _workReal[j] = tempR;
            _workImag[j] = tempI;
        }
        int k = n / 2;
        while (k <= j) {
            j -= k;
            k /= 2;
        }
        j += k;
    }

    for (int len = 2; len <= n; len <<= 1) {
        float angle = -2.0f * (float)M_PI / (float)len;
        float wlenR = cosf(angle);
        float wlenI = sinf(angle);

        for (int i = 0; i < n; i += len) {
            float wR = 1.0f;
            float wI = 0.0f;
            for (int k = 0; k < len / 2; k++) {
                int u = i + k;
                int v = i + k + len / 2;

                float vR = _workReal[v] * wR - _workImag[v] * wI;
                float vI = _workReal[v] * wI + _workImag[v] * wR;

                _workReal[v] = _workReal[u] - vR;
                _workImag[v] = _workImag[u] - vI;
                _workReal[u] = _workReal[u] + vR;
                _workImag[u] = _workImag[u] + vI;

                float nextWR = wR * wlenR - wI * wlenI;
                float nextWI = wR * wlenI + wI * wlenR;
                wR = nextWR;
                wI = nextWI;
            }
        }
    }
}

void StructuralFFTAnalyzer::computeWindow(uint16_t n, const float *window, float &peakFreqHz,
                                          float &peakMagnitude, float &resonantBandEnergy,
                                          float centerResonantFreqHz, float bandWidthHz,
                                          bool restrictPeakToBand) {
    if (_sampleCount < n) {
        peakFreqHz = 0.0f;
        peakMagnitude = 0.0f;
        resonantBandEnergy = 0.0f;
        return;
    }

    // Copy most recent n samples in chronological order and combine per-axis power spectra
    // (rotation-invariant RSS magnitude avoids axis-switching discontinuities & leakage)
    uint16_t startIdx = (_sampleIndex + FFT_N - n) % FFT_N;
    uint16_t halfN = n / 2;

    float power[FFT_N / 2];
    for (uint16_t k = 0; k < halfN; k++) {
        power[k] = 0.0f;
    }

    const float *axes[3] = { _sampleBufX, _sampleBufY, _sampleBufZ };
    // Normalize Hann-windowed single-sided FFT magnitude directly to physical peak g
    // (coherent gain = 0.5, single-sided factor = 2/N => scale = 4.0 / N)
    float scale = 4.0f / (float)n;
    float scaleSq = scale * scale;

    for (uint8_t a = 0; a < 3; a++) {
        const float *buf = axes[a];
        float mean = 0.0f;
        for (uint16_t i = 0; i < n; i++) {
            uint16_t idx = (startIdx + i) % FFT_N;
            _workReal[i] = buf[idx];
            mean += _workReal[i];
        }
        mean /= (float)n;

        for (uint16_t i = 0; i < n; i++) {
            _workReal[i] = (_workReal[i] - mean) * window[i];
            _workImag[i] = 0.0f;
        }

        radix2FFT(n);

        for (uint16_t k = 1; k < halfN; k++) {
            power[k] += (_workReal[k] * _workReal[k] + _workImag[k] * _workImag[k]) * scaleSq;
        }
    }

    float binWidth = (float)FFT_SAMPLE_RATE / (float)n;
    float maxMag = 0.0f;
    uint16_t maxBin = 1;

    float mag[FFT_N / 2];
    mag[0] = 0.0f;

    for (uint16_t k = 1; k < halfN; k++) {
        float m = sqrtf(power[k]);
        mag[k] = m;
        bool inBand = !restrictPeakToBand ||
                      (fabsf((float)k * binWidth - centerResonantFreqHz) <= bandWidthHz);
        if (inBand && m > maxMag) {
            maxMag = m;
            maxBin = k;
        }
    }

    peakMagnitude = maxMag;

    if (maxMag < 0.015f) {
        peakFreqHz = 0.0f;
        resonantBandEnergy = 0.0f;
        return;
    }

    // Parabolic interpolation around peak bin
    if (maxBin > 1 && maxBin < (halfN - 1)) {
        float alpha = mag[maxBin - 1];
        float beta  = mag[maxBin];
        float gamma = mag[maxBin + 1];
        float denom = 2.0f * (2.0f * beta - alpha - gamma);
        float delta = (denom != 0.0f) ? (gamma - alpha) / denom : 0.0f;
        peakFreqHz = ((float)maxBin + delta) * binWidth;
    } else {
        peakFreqHz = (float)maxBin * binWidth;
    }

    float totalBandEnergy = 0.0f;
    for (uint16_t k = 1; k < halfN; k++) {
        float freq = (float)k * binWidth;
        if (fabsf(freq - centerResonantFreqHz) <= bandWidthHz) {
            totalBandEnergy += (mag[k] * mag[k]);
        }
    }
    resonantBandEnergy = sqrtf(totalBandEnergy);
}

void StructuralFFTAnalyzer::compute(float &peakFreqHz, float &peakMagnitude, float &resonantBandEnergy,
                                    float centerResonantFreqHz, float bandWidthHz) {
    computeWindow(FFT_FAST_N, _windowFast, peakFreqHz, peakMagnitude, resonantBandEnergy,
                  centerResonantFreqHz, bandWidthHz);
}

void StructuralFFTAnalyzer::computeFine(float &peakFreqHz, float &peakMagnitude, float &resonantBandEnergy,
                                        float centerResonantFreqHz, float bandWidthHz,
                                        bool restrictPeakToBand) {
    computeWindow(FFT_N, _windowFine, peakFreqHz, peakMagnitude, resonantBandEnergy,
                  centerResonantFreqHz, bandWidthHz, restrictPeakToBand);
}
