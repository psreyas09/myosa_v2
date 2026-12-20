/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Dual-Rate Fast Fourier Transform (64-pt Fast + 256-pt Fine)
 * File: fft_analyzer.h
 * Note: At 100 Hz, bin spacing is 1.5625 Hz (64-pt, 0.64 s) and 0.390625 Hz (256-pt, 2.56 s).
 *       Intended for scaled lab prototypes and >= 2 Hz structural/secondary modes;
 *       full-scale crane fundamentals (0.1-0.2 Hz) require longer observation windows.
 */

#ifndef FFT_ANALYZER_H
#define FFT_ANALYZER_H

#include <Arduino.h>
#include <math.h>

#define FFT_FAST_N 64
#define FFT_N 256           // 256-sample circular history supports both 64-pt and 256-pt FFT
#define FFT_SAMPLE_RATE 100 // 100 Hz sampling rate (10 ms period, Nyquist = 50 Hz)

class StructuralFFTAnalyzer {
public:
    StructuralFFTAnalyzer();

    void reset();
    void addSample(float sample);
    void addSample3D(float dx, float dy, float dz);

    bool isReady() const;     // True once 64 samples are available (fast path)
    bool isFineReady() const; // True once 256 samples are available (slow path)

    // Fast 64-point FFT (~1.56 Hz/bin, low-latency safety trip path)
    void compute(float &peakFreqHz, float &peakMagnitude, float &resonantBandEnergy,
                 float centerResonantFreqHz, float bandWidthHz = 2.5f);

    // Fine 256-point FFT (~0.39 Hz/bin + parabolic interpolation, structural drift path)
    void computeFine(float &peakFreqHz, float &peakMagnitude, float &resonantBandEnergy,
                     float centerResonantFreqHz, float bandWidthHz = 2.5f,
                     bool restrictPeakToBand = false);

private:
    float _sampleBufX[FFT_N];
    float _sampleBufY[FFT_N];
    float _sampleBufZ[FFT_N];
    float _workReal[FFT_N];
    float _workImag[FFT_N];
    float _windowFast[FFT_FAST_N];
    float _windowFine[FFT_N];
    uint16_t _sampleIndex;
    uint16_t _sampleCount;

    void radix2FFT(uint16_t n);
    void computeWindow(uint16_t n, const float *window, float &peakFreqHz,
                       float &peakMagnitude, float &resonantBandEnergy,
                       float centerResonantFreqHz, float bandWidthHz,
                       bool restrictPeakToBand = false);
};

#endif // FFT_ANALYZER_H
