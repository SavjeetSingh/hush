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

// Real capture devices from `pactl -f json list sources`, as
// [{name, description}], leaving out sink monitors and virtual sources
// (Hush's own, Omarchy's Mic FX, and any other filter).
QVariantList parseMicrophones(const QByteArray &pactlJson);

// RNNoise only passes audio it is this sure (in percent) is a voice, so
// strength 0 lets everything RNNoise cleaned through and 100 gates hard.
int vadThreshold(int strength);

// The rumble filter stays in the graph so it can be switched live; "off" is
// a cutoff below anything audible.
double highpassFrequency(bool enabled);

// A standalone PipeWire config that runs one filter chain from `microphone`
// to the Hush Microphone: high-pass, then RNNoise.
QByteArray config(const QString &microphone, int strength, bool highpass);

// The pw-cli arguments that change strength and rumble on the running chain
// without restarting it, so apps using the Hush Microphone never lose it.
QStringList liveParams(int strength, bool highpass);

// Peak level of a block of float samples as 0..1 on a -60..0 dBFS scale.
double level(const float *samples, qsizetype count);

// Where RNNoise's LADSPA plugin is, or empty when it isn't installed.
QString findRnnoise(const QStringList &searchPath = {});

} // namespace Chain
