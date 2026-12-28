#include "midi_editor.h"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wswitch-enum")          // the switches that leave some out have a default

#include "model/Clip.cpp"
#include "model/Edits.cpp"
#include "model/Session.cpp"
#include "model/Gestures.cpp"
#include "io/MidiFiles.cpp"
#include "view/Theme.cpp"
#include "view/Look.cpp"
#include "view/PianoRoll.cpp"

JUCE_END_IGNORE_WARNINGS_GCC_LIKE
