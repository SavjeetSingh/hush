#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantList>

// Everything about Hush's PipeWire filter chain that doesn't need a running
// PipeWire: the config it writes, the parameters it sets live, and how it
// reads pactl's output. Kept free of processes so the tests can cover it.
namespace Chain {

// The virtual microphone Hush adds. Apps pick it by this description.
inline const QString NodeName = QStringLiteral("hush_mic");
// The filter chain's input stream; its controls are set on this node.
inline const QString CaptureName = QStringLiteral("hush_mic.capture");
inline const QString NodeDescription = QStringLiteral("Hush Microphone");

// The noise removers Hush can run. DeepFilterNet is a deep-learning model and
// sounds closest to NVIDIA Broadcast; RNNoise is lighter on the CPU.
inline const QString DeepFilter = QStringLiteral("deepfilter");
inline const QString RNNoise = QStringLiteral("rnnoise");
QStringList engines();

// The LADSPA library each engine needs, and the package that ships it.
QString pluginFile(const QString &engine);
QString packageName(const QString &engine);

// Where an engine's plugin is installed, or empty when it isn't.
QString findPlugin(const QString &engine, const QStringList &searchPath = {});

// Real capture devices from `pactl -f json list sources`, as
// [{name, description}], leaving out sink monitors and virtual sources
// (Hush's own, Omarchy's Mic FX, and any other filter).
QVariantList parseMicrophones(const QByteArray &pactlJson);

// RNNoise only passes audio it is this sure (in percent) is a voice, so
// strength 0 lets everything RNNoise cleaned through and 100 gates hard.
int vadThreshold(int strength);

// DeepFilterNet removes at most this many dB of noise; 100 means no limit.
// Strength 0 still takes the edge off (6 dB) rather than doing nothing.
int attenuationLimit(int strength);

// Mic boost in dB (0..24) as the linear gain PipeWire's mixer takes.
double boostGain(int boostDb);

// The rumble filter stays in the graph so it can be switched live; "off" is
// a cutoff below anything audible.
double highpassFrequency(bool enabled);

// A standalone PipeWire config that runs one filter chain from `microphone`
// to the Hush Microphone: high-pass, then the engine.
QByteArray config(const QString &engine, const QString &microphone, int strength, bool highpass, int boostDb = 0);

// The pw-cli arguments that change strength and rumble on the running chain
// without restarting it, so apps using the Hush Microphone never lose it.
QStringList liveParams(const QString &engine, int strength, bool highpass, int boostDb = 0);

// Peak level of a block of float samples as 0..1 on a -60..0 dBFS scale.
double level(const float *samples, qsizetype count);

} // namespace Chain
