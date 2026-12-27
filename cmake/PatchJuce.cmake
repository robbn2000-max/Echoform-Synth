# JUCE offers the host one parameter for each of the 130 MIDI controllers on 16 channels: 2080 entries called "MIDI CC 0|7",
# listed before the real controls of the plug-in (seen in Cubase). CELL listens to six controllers. Only those get a
# parameter, marked as hidden; all others share one that does nothing. Run by FetchContent after the download.
set(f "modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
file(READ "${f}" s)
if(NOT s MATCHES "CELL: only controllers in use")
  set(old "                midiControllerToParameter[c][i] = static_cast<Vst::ParamID> (p) + parameterToMidiControllerOffset;")
  set(new "                // CELL: only controllers in use (wheel, sustain, sound off, notes off, pressure, pitch bend)
                const bool used = i == 1 || i == 64 || i == 120 || i == 123 || i == Vst::kAfterTouch || i == Vst::kPitchBend;
                midiControllerToParameter[c][i] = static_cast<Vst::ParamID> (used ? p : 0) + parameterToMidiControllerOffset;")
  string(FIND "${s}" "${old}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "PatchJuce: JUCE has changed, please check the MIDI controller mapping")
  endif()
  string(REPLACE "${old}" "${new}" s "${s}")
  string(REPLACE "                parameters.addParameter (new Vst::Parameter (toString (\"MIDI CC \"" "                if (used || p == 0)
                parameters.addParameter (new Vst::Parameter (toString (\"MIDI CC \"" s "${s}")
  string(REPLACE "+ parameterToMidiControllerOffset, nullptr, 0, 0,
                                         0, Vst::kRootUnitId));" "+ parameterToMidiControllerOffset, nullptr, i == Vst::kPitchBend ? 0.5 : 0.0, 0,
                                         Vst::ParameterInfo::kIsHidden, Vst::kRootUnitId));" s "${s}")
  if(NOT s MATCHES "kIsHidden, Vst::kRootUnitId")
    message(FATAL_ERROR "PatchJuce: hidden flag not set")
  endif()
  file(WRITE "${f}" "${s}")
  message(STATUS "JUCE: MIDI controller parameters reduced")
endif()
