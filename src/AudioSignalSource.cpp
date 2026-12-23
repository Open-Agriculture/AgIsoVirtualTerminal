/*******************************************************************************
** @file       AudioSignalSource.cpp
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AudioSignalSource.hpp"

#include <algorithm>
#include <cmath>

void AudioSignalSource::play(std::uint8_t activations, std::uint16_t frequency, std::uint16_t onTime, std::uint16_t offTime, std::uint8_t volumePercent)
{
	const juce::SpinLock::ScopedLockType scopedLock(lock);
	remainingActivations = activations;
	frequencyHz = frequency;
	onTimeMs = onTime;
	offTimeMs = offTime;
	level = FULL_VOLUME_LEVEL * static_cast<float>(volumePercent) / 100.0f;
	sampleInActivation = 0;
	phase = 0.0;
}

void AudioSignalSource::stop()
{
	const juce::SpinLock::ScopedLockType scopedLock(lock);
	remainingActivations = 0;
}

void AudioSignalSource::set_volume(std::uint8_t volumePercent)
{
	const juce::SpinLock::ScopedLockType scopedLock(lock);
	level = FULL_VOLUME_LEVEL * static_cast<float>(volumePercent) / 100.0f;
}

void AudioSignalSource::prepareToPlay(int, double newSampleRate)
{
	const juce::SpinLock::ScopedLockType scopedLock(lock);
	sampleRate = newSampleRate;
}

void AudioSignalSource::releaseResources()
{
}

void AudioSignalSource::getNextAudioBlock(const juce::AudioSourceChannelInfo &bufferToFill)
{
	const juce::SpinLock::ScopedLockType scopedLock(lock);

	for (int i = 0; i < bufferToFill.numSamples; i++)
	{
		const float sample = next_sample();

		for (int channel = 0; channel < bufferToFill.buffer->getNumChannels(); channel++)
		{
			bufferToFill.buffer->setSample(channel, bufferToFill.startSample + i, sample);
		}
	}
}

float AudioSignalSource::next_sample()
{
	if (0 == remainingActivations)
	{
		return 0.0f;
	}

	const auto onSamples = std::max<std::int64_t>(1, static_cast<std::int64_t>(sampleRate * onTimeMs / 1000.0));
	const auto offSamples = static_cast<std::int64_t>(sampleRate * offTimeMs / 1000.0);
	float sample = 0.0f;

	if (sampleInActivation < onSamples)
	{
		// The VT limits the frequency to what it can play (ISO 11783-6 F.10)
		const double frequency = juce::jlimit(MIN_FREQUENCY_HZ, std::min(MAX_FREQUENCY_HZ, sampleRate / 2.0), frequencyHz);
		const double fadeSamples = std::max(1.0, sampleRate * FADE_SECONDS);
		const double fade = std::min({ 1.0, (sampleInActivation + 1) / fadeSamples, (onSamples - sampleInActivation) / fadeSamples });

		sample = level * static_cast<float>(fade * std::sin(phase));
		phase = std::fmod(phase + juce::MathConstants<double>::twoPi * frequency / sampleRate, juce::MathConstants<double>::twoPi);
	}

	sampleInActivation++;
	if (sampleInActivation >= (onSamples + offSamples))
	{
		sampleInActivation = 0;
		phase = 0.0;
		remainingActivations--;
	}
	return sample;
}
