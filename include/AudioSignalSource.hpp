//================================================================================================
/// @file AudioSignalSource.hpp
///
/// @brief Plays the tone of a Control Audio Signal command
/// @author The Open-Agriculture Developers
///
/// @copyright The Open-Agriculture Developers
//================================================================================================

#ifndef AUDIO_SIGNAL_SOURCE_HPP
#define AUDIO_SIGNAL_SOURCE_HPP

#include "JuceHeader.h"

#include <cstdint>

/// @brief A sine tone that is on and off a number of times, set from the message thread and read by the audio thread
class AudioSignalSource : public juce::AudioSource
{
public:
	/// @brief Starts a tone, replacing the one that is playing
	/// @param[in] activations How many times the tone is played
	/// @param[in] frequency The tone frequency in Hz, limited to what can be played
	/// @param[in] onTime How long each tone is played, in ms
	/// @param[in] offTime The pause after each tone, in ms
	/// @param[in] volumePercent The volume, 0 to 100
	void play(std::uint8_t activations, std::uint16_t frequency, std::uint16_t onTime, std::uint16_t offTime, std::uint8_t volumePercent);

	/// @brief Stops the tone
	void stop();

	/// @brief Changes the volume of the tone
	/// @param[in] volumePercent The volume, 0 to 100
	void set_volume(std::uint8_t volumePercent);

	void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
	void releaseResources() override;
	void getNextAudioBlock(const juce::AudioSourceChannelInfo &bufferToFill) override;

private:
	/// @brief Returns the next sample and moves on, 0 between the tones and after the last one
	float next_sample();

	static constexpr float FULL_VOLUME_LEVEL = 0.5f; ///< Leaves headroom next to the alarm clips
	static constexpr double FADE_SECONDS = 0.002; ///< Fades each tone in and out, so it does not click
	static constexpr double MIN_FREQUENCY_HZ = 20.0;
	static constexpr double MAX_FREQUENCY_HZ = 20000.0;

	juce::SpinLock lock; ///< Guards everything below, which the audio thread reads
	double sampleRate = 44100.0;
	std::uint8_t remainingActivations = 0;
	double frequencyHz = 0.0;
	std::uint16_t onTimeMs = 0;
	std::uint16_t offTimeMs = 0;
	float level = 0.0f;
	std::int64_t sampleInActivation = 0;
	double phase = 0.0;
};

#endif // AUDIO_SIGNAL_SOURCE_HPP
