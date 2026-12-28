/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 midi_editor
  vendor:             Alex
  version:            0.1.0
  name:               MIDI Editor
  description:        A piano roll with controller lanes, any look, undo, and a player for the audio thread.
  dependencies:       juce_gui_basics, juce_audio_basics, edit_history
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <edit_history/edit_history.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** How to use it: docs/MIDI_EDITOR.md. model/ needs no JUCE. */
#include "model/Clip.h"
#include "model/Edits.h"
#include "model/Session.h"
#include "model/Gestures.h"
#include "model/Player.h"
#include "io/MidiFiles.h"
#include "view/Theme.h"
#include "view/Look.h"
#include "view/PianoRoll.h"
