#include <juce_audio_utils/juce_audio_utils.h>
#if JUCE_WINDOWS
#include <windows.h>
#endif
int main(int argc,char** argv){
 if(argc!=3)return 2;
#if JUCE_WINDOWS
 SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
 juce::ScopedJuceInitialiser_GUI init;
 juce::VST3PluginFormat format;
 juce::OwnedArray<juce::PluginDescription> descriptions;
 format.findAllTypesForFile(descriptions,juce::String::fromUTF8(argv[1]));
 juce::XmlElement root("VST3_SCAN");
 for(auto* d:descriptions)if(!d->isInstrument)root.addChildElement(d->createXml().release());
 return root.writeTo(juce::File(juce::String::fromUTF8(argv[2])))?0:3;
}
