# CELL's patch, and one of our own: the chord track of the host (VST3 process context) is handed on, which JUCE leaves out.
# Run inside the JUCE folder. It changes only the copy of JUCE that Songstarter downloads.
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/PatchJuce.cmake")
set(f "modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
file(READ "${f}" s)
if(NOT s MATCHES "songstarterHostChord")
  string(FIND "${s}" "            processContext = *data.processContext;" at)
  string(FIND "${s}" "#if JucePlugin_Build_VST3" top)
  if(at EQUAL -1 OR top EQUAL -1)
    message(FATAL_ERROR "PatchJuce: JUCE has changed, please check the process context")
  endif()
  string(REPLACE "            processContext = *data.processContext;" "            processContext = *data.processContext;
            // Songstarter: the chord under the play position
            if (songstarterHostChord != nullptr && (processContext.state & Vst::ProcessContext::kChordValid) != 0)
                songstarterHostChord (getPluginInstance(), processContext.chord.keyNote, processContext.chord.chordMask);" s "${s}")
  string(SUBSTRING "${s}" 0 ${top} a)
  string(SUBSTRING "${s}" ${top} -1 b)
  file(WRITE "${f}" "${a}namespace juce { class AudioProcessor; }\nextern void (*songstarterHostChord) (juce::AudioProcessor&, int keyNote, int mask);\n\n${b}")
  message(STATUS "JUCE: chord track of the host")
endif()
