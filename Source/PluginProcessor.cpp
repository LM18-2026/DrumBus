#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>
#include <cmath>
DrumBusProcessor::DrumBusProcessor()
 :juce::AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
 state(*this,nullptr,"PARAMS",params()){
 for(int k=0;k<fftSize;++k)window[k]=0.5f-0.5f*std::cos(juce::MathConstants<float>::twoPi*(float)k/(fftSize-1));
 // The IR is loaded and amplitude-normalised in prepareToPlay.

 insertFormats.addFormat(new juce::VST3PluginFormat());
 startTimerHz(10);
}
juce::AudioProcessorValueTreeState::ParameterLayout DrumBusProcessor::params(){
 std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"listen",1},"Analyse",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"enable",1},"Auto EQ",true));
 // Retain the old parameter ID/index for existing Cubase sessions and automation.
 // V0.58 no longer uses this value: the match EQ is always fully serial.
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"blend",1},"Legacy EQ Blend (inactive)",juce::NormalisableRange<float>(0.f,100.f,1.f),100.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"strength",1},"Match Depth",juce::NormalisableRange<float>(0.f,100.f,1.f),35.f));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tiltEnable",1},"Tilt EQ Enabled",false));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tiltDb",1},"Tilt dB",juce::NormalisableRange<float>(-12.f,12.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reverbMix",1},"Reverb Dry Wet",juce::NormalisableRange<float>(0.f,100.f,1.f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reverbLength",1},"Reverb IR Length",juce::NormalisableRange<float>(-100.f,100.f,1.f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"ambienceIR",1},"Ambience IR",juce::StringArray{"LexRoom1","Not Near","5 m","15 m"},0));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reverbEnable",1},"Reverb Enabled",true));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"compEnable",1},"FET Compressor Enabled",false));
 p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"compMode",1},"FET Channel Mode",juce::StringArray{"Stereo","Dual Mono"},0));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"compInput",1},"FET Input dB",juce::NormalisableRange<float>(-24.f,24.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"compOutput",1},"FET Output dB",juce::NormalisableRange<float>(-18.f,18.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"compAttack",1},"FET Attack ms",juce::NormalisableRange<float>(0.02f,0.8f,0.01f),0.3f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"compRelease",1},"FET Release ms",juce::NormalisableRange<float>(50.f,1100.f,1.f),200.f));
 p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"compRatio",1},"FET Ratio",juce::StringArray{"4:1","8:1","12:1","20:1"},0));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"sweetEnable",1},"Sweet Energy Enabled",false));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetBass",1},"RedEQ Bass Percent",juce::NormalisableRange<float>(-100.f,100.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetTreble",1},"RedEQ Treble Percent",juce::NormalisableRange<float>(-100.f,100.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetFreq",1},"Sweet Param Hz",juce::NormalisableRange<float>(20.f,20000.f,0.1f,0.25f),1000.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetGain",1},"Sweet Param dB",juce::NormalisableRange<float>(-24.f,24.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetQ",1},"Sweet Param Q",juce::NormalisableRange<float>(0.1f,20.f,0.01f,0.35f),1.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sweetSat",1},"Sweet Param SAT",juce::NormalisableRange<float>(0.f,100.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"referenceType",1},"Reference",juce::StringArray{"KIT","KICK","SNARE","HIHAT","TOMS","AG1","PNO1","CUSTOM"},0));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"matchOutput",1},"Match Output dB",juce::NormalisableRange<float>(-24.f,24.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"globalOutput",1},"Global Output dB",juce::NormalisableRange<float>(-24.f,24.f,0.1f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"globalBypass",1},"Global Bypass",false));
 p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"moduleOrder",1},"Module Order",juce::StringArray{"Ambience > 1176","1176 > Ambience"},0));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"deessEnd",1},"Deesser End of Chain",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"deessDual",1},"Deesser Dual Mono",false));
 for(int b=0;b<2;++b){
  const auto prefix=juce::String("ds")+juce::String(b);
  auto f=[&](const char* id,float lo,float hi,float step,float def){p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{prefix+id,1},prefix+id,juce::NormalisableRange<float>(lo,hi,step),def));};
  f("Freq",b?6000.f:2000.f,b?16000.f:7000.f,1.f,b?9000.f:4000.f);
  f("Q",0.5f,5.f,0.01f,1.f);f("Sens",-60.f,20.f,0.1f,-10.f);f("Range",0.f,12.f,0.1f,6.f);f("Attack",0.1f,20.f,0.1f,2.f);f("Release",10.f,300.f,1.f,80.f);
  for(auto id:{"On","Listen","Delta"})p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{prefix+id,1},prefix+id,false));
 }
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"powerEnable",1},"Power EQ Enabled",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"powerDelta",1},"Power SAT Delta",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"powerCut",1},"Power LoCut 250 Hz",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"deessSection",1},"Deesser Section",true));
 for(const auto* id:{"mudOn","mudEnd","mudDual","mudListen","mudDelta"})p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id,1},id,false));
 auto mudParam=[&](const char* id,const char* name,float lo,float hi,float def,float step,float skew){p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,juce::NormalisableRange<float>(lo,hi,step,skew),def));};
 mudParam("mudHP","DeMudder High Pass",20,2000,120,1,0.35f);
 mudParam("mudLP","DeMudder Low Pass",50,5000,450,1,0.35f);
 mudParam("mudThreshold","DeMudder Threshold",-60,20,-20,0.1f,1);
 mudParam("mudRange","DeMudder Range",0,24,6,0.1f,1);
 mudParam("mudAttack","DeMudder Attack",0,300,20,0.1f,0.5f);
 mudParam("mudRelease","DeMudder Release",5,500,150,1,0.5f);
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"wetLoCut",1},"Ambience Wet Lo Cut",juce::NormalisableRange<float>(0.f,500.f,1.f),0.f));
 p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"wetHiCut",1},"Ambience Wet Hi Cut",juce::NormalisableRange<float>(1500.f,20000.f,1.f),20000.f));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"wetInvert",1},"Ambience Wet Polarity Invert",false));
 p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"insertMode",1},"VST Insert Mode",false));
 return {p.begin(),p.end()};
}
int DrumBusProcessor::bandForFrequency(double hz) const {
 if(hz<25.0||hz>20000.0)return -1;
 const double x=std::log(hz/25.0)/std::log(20000.0/25.0);
 return juce::jlimit(0,bands-1,(int)(x*bands));
}
void DrumBusProcessor::analyseFrame(const float* samples,std::array<double,bands>& totals){
 std::fill(fftData.begin(),fftData.end(),0.f);
 for(int i=0;i<fftSize;++i)fftData[i]=samples[i]*window[i];
 fft.performRealOnlyForwardTransform(fftData.data());
 std::array<int,bands> binCount{};
 std::array<double,bands> framePower{};
 for(int i=1;i<fftSize/2;++i){
  int b=bandForFrequency(i*rate/fftSize);
  if(b>=0){
   const double re=fftData[2*i],im=fftData[2*i+1];
   framePower[(size_t)b]+=(re*re+im*im);
   ++binCount[(size_t)b];
  }
 }
 // Average spectral power per FFT bin, not summed band energy.
 for(int b=0;b<bands;++b)if(binCount[(size_t)b]>0)
  totals[(size_t)b]+=framePower[(size_t)b]/binCount[(size_t)b];
}
void DrumBusProcessor::analyseReference(){
 juce::WavAudioFormat wav;
 auto* stream=new juce::MemoryInputStream(BinaryData::REFNoise1_wav,(size_t)BinaryData::REFNoise1_wavSize,false);
 std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(stream,true));
 reference.fill(0.0);
 if(!reader)return;
 juce::AudioBuffer<float> temp(2,fftSize);
 std::array<double,bands> sums{};
 int frames=0;
 for(juce::int64 offset=0;offset+fftSize<=reader->lengthInSamples;offset+=fftSize/2){
  temp.clear();
  reader->read(&temp,0,fftSize,offset,true,true);
  for(int i=0;i<fftSize;++i)frame[i]=temp.getSample(0,i);
  // Reference FFT must use the WAV sample rate, not the host sample rate.
  const double hostRate=rate;rate=reader->sampleRate;
  analyseFrame(frame.data(),sums);rate=hostRate;
  ++frames;
 }
 for(int b=0;b<bands;++b)reference[b]=sums[b]/juce::jmax(1,frames);
}
void DrumBusProcessor::prepareToPlay(double sr,int block){
 rate=sr;
 insertBlockSize=block;
 insertMidi.ensureSize(4096);
 {juce::ScopedLock lock(insertLock);for(auto& slot:inserts)if(slot.instance)slot.instance->prepareToPlay(sr,block);}
 autoRemaining=autoSettle=0;autoGainStatus.store(0);autoGainRequest.store(false);
 powerLow={};powerCutMix.reset(sr,0.02);powerDeltaMix.reset(sr,0.02);powerCutMix.setCurrentAndTargetValue(0.f);powerDeltaMix.setCurrentAndTargetValue(0.f);
 deess={};mud={};mudMix=0;for(auto& v:mudGR)v.store(0);
 bypassDry.setSize(2,juce::jmax(1,block));
 for(auto* v:{&matchOutputSmooth,&globalOutputSmooth,&bypassSmooth})v->reset(sr,0.02);
 matchOutputSmooth.setCurrentAndTargetValue(1.f);globalOutputSmooth.setCurrentAndTargetValue(1.f);bypassSmooth.setCurrentAndTargetValue(0.f);
 captureSize=(int)std::ceil(sr*5.0);
 captured.setSize(1,captureSize);
 processed.setSize(2,juce::jmax(1,block));
 reverbBuffer.setSize(2,juce::jmax(1,block));
 reverb.prepare({sr,(juce::uint32)juce::jmax(1,block),2});
 wetHP={};wetLP={};
 for(auto* sm:{&wetHPHz,&wetLPHz,&wetHPMix,&wetLPMix,&wetPolarity})sm->reset(sr,0.03);
 const float wh=state.getRawParameterValue("wetLoCut")->load(),wl=state.getRawParameterValue("wetHiCut")->load();
 wetHPHz.setCurrentAndTargetValue(juce::jmax(1.f,wh));wetLPHz.setCurrentAndTargetValue(wl);
 wetHPMix.setCurrentAndTargetValue(wh>0?1.f:0.f);wetLPMix.setCurrentAndTargetValue(wl<20000?1.f:0.f);
 wetPolarity.setCurrentAndTargetValue(state.getRawParameterValue("wetInvert")->load()>0.5f?-1.f:1.f);
 reverbMix.reset(sr,0.03);
 reverbMix.setCurrentAndTargetValue(0.f);
 lastReverbLength=0.f;
 eqLevelGain=1.f;
 rmsInputSum=rmsOutputSum=0.0;rmsSamples=0;rmsTrim=1.f;
 rmsTrimSmooth.reset(sr,0.15);rmsTrim=savedRmsTrim.load();rmsTrimSmooth.setCurrentAndTargetValue(rmsTrim);
 insertDryDelay.setSize(2,maxInsertLatency+1);
 insertDryDelay.clear();insertDryWrite=0;
 updateInsertLatency();
 sweetBassSmooth.reset(sr,0.04);sweetTrebleSmooth.reset(sr,0.04);
 sweetGainSmooth.reset(sr,0.04);sweetSatSmooth.reset(sr,0.04);
 sweetBassSmooth.setCurrentAndTargetValue(0.f);sweetTrebleSmooth.setCurrentAndTargetValue(0.f);
 sweetGainSmooth.setCurrentAndTargetValue(0.f);sweetSatSmooth.setCurrentAndTargetValue(0.f);
 for(auto& ch:sweetBass)for(auto& f:ch)f.reset();
 for(auto& ch:sweetTreble)for(auto& f:ch)f.reset();
 for(auto& f:sweetParam)f.reset();
 tiltLowState.fill(0.f);
 tiltGainSmooth.reset(sr,0.025);tiltGainSmooth.setCurrentAndTargetValue(0.f);
 tiltLowCoeff=(float)std::exp(-juce::MathConstants<double>::twoPi*1000.0/sr);
 compEnvelope.fill(0.f);compGainDb.fill(0.f);compStereoEnvelope=0.f;compStereoGainDb=0.f;
 compGrVuState=0.f;compReductionDb.store(0.f);compGrVuDb.store(0.f);
 compModeSmooth.reset(sr,0.03);
 compModeSmooth.setCurrentAndTargetValue(state.getRawParameterValue("compMode")->load()>0.5f?1.f:0.f);
 compEnableSmooth.reset(sr,0.02);compEnableSmooth.setCurrentAndTargetValue(0.f);
 lastReverbLength=state.getRawParameterValue("reverbLength")->load();
 lastAmbienceIR=(int)state.getRawParameterValue("ambienceIR")->load();
 loadScaledReverb(lastReverbLength,lastAmbienceIR);
 captured.clear();
 capturedCount.store(0);
 readyToMatch.store(false);
 matched.store(false);
 analysisPercent.store(0);
 wasListening=false;
 lastStrength=*state.getRawParameterValue("strength");
 for(auto& bank:eqBanks)for(auto& channel:bank)for(auto& filter:channel)filter.reset();
 activeEqBank.store(0);pendingEqBank.store(-1);eqCrossfading.store(false);eqFadeRemaining=0;
 eqFadeTotal=juce::jmax(1,(int)std::round(sr*0.05));
 analyseReference();
 restoreSavedMatch();
}
void DrumBusProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer&){
 juce::ScopedNoDenormals nd;
 const int n=buffer.getNumSamples();
 if(buffer.getNumChannels()<2)return;
 if(autoGainRequest.exchange(false)){autoIn=autoOut=0;autoRemaining=juce::roundToInt(rate*5.0);autoSettle=juce::roundToInt(rate*0.05);}
 const bool canBypass=n<=bypassDry.getNumSamples();
 if(canBypass){
  const int capacity=insertDryDelay.getNumSamples();
  const int latency=juce::jlimit(0,maxInsertLatency,insertLatency.load());
  if(capacity>latency){
   for(int i=0;i<n;++i){
    const int read=(insertDryWrite+capacity-latency)%capacity;
    for(int c=0;c<2;++c){
     insertDryDelay.setSample(c,insertDryWrite,buffer.getSample(c,i));
     bypassDry.setSample(c,i,insertDryDelay.getSample(c,read));
    }
    if(++insertDryWrite>=capacity)insertDryWrite=0;
   }
  }else for(int c=0;c<2;++c)bypassDry.copyFrom(c,0,buffer,c,0,n);
 }
 if(resetRequested.exchange(false)){autoRemaining=autoSettle=0;autoGainStatus.store(0);autoGainRequest.store(false);matched.store(false);pendingEqBank.store(-1);eqFadeRemaining=0;eqCrossfading.store(false);capturedCount.store(0);readyToMatch.store(false);analysisPercent.store(0);rmsInputSum=rmsOutputSum=0;rmsSamples=0;rmsTrim=1.f;rmsTrimSmooth.setTargetValue(1.f);wasListening=false;deess={};mud={};mudMix=0;for(auto& v:mudGR)v.store(0);powerLow={};for(auto& f:sweetParam)f.reset();for(auto& ch:sweetBass)for(auto& f:ch)f.reset();for(auto& ch:sweetTreble)for(auto& f:ch)f.reset();reverb.reset();compEnvelope={};compGainDb={};compStereoEnvelope=compStereoGainDb=compGrVuState=0.f;}
 if(autoEqResetRequested.exchange(false)){
  pendingEqBank.store(-1);eqFadeRemaining=0;eqCrossfading.store(false);
  matched.store(false);capturedCount.store(0);readyToMatch.store(false);analysisPercent.store(0);
  rmsInputSum=rmsOutputSum=0.0;rmsSamples=0;rmsTrim=1.f;rmsTrimSmooth.setTargetValue(1.f);wasListening=false;
 }
 if(restoreRmsRequested.exchange(false)){rmsTrim=savedRmsTrim.load();rmsTrimSmooth.setCurrentAndTargetValue(rmsTrim);}
 const bool listening=*state.getRawParameterValue("listen")>0.5f;
 double inputPowerBlock=0.0,inputPeakBlock=0.0;
 for(int c=0;c<2;++c){const auto* d=buffer.getReadPointer(c);for(int i=0;i<n;++i){inputPowerBlock+=(double)d[i]*d[i];inputPeakBlock=juce::jmax(inputPeakBlock,(double)std::abs(d[i]));}}
 const double inputRmsBlock=std::sqrt(inputPowerBlock/juce::jmax(1,2*n));
 // Meter values are updated after the complete block; input is captured here.
 if(listening && !wasListening){
  // A new session always discards the previous EQ before recording.
  matched.store(false,std::memory_order_release);
  capturedCount.store(0,std::memory_order_release);
  rmsInputSum=rmsOutputSum=0.0;rmsSamples=0;
  rmsTrim=1.f;savedRmsTrim.store(1.f);rmsTrimSmooth.setTargetValue(1.f);
  analysisPercent.store(0);
  readyToMatch.store(false,std::memory_order_release);
 }
 wasListening=listening;
 if(listening && rmsSamples<captureSize){
  const int count=juce::jmin(n,captureSize-rmsSamples);
  for(int c=0;c<2;++c){const auto* d=buffer.getReadPointer(c);for(int i=0;i<count;++i)rmsInputSum+=(double)d[i]*d[i];}
 }
 if(listening && !readyToMatch.load(std::memory_order_acquire)){
  int start=capturedCount.load(std::memory_order_relaxed);
  if(start<captureSize){
   const int count=juce::jmin(n,captureSize-start);
   auto* dest=captured.getWritePointer(0)+start;
   auto* l=buffer.getReadPointer(0);
   auto* r=buffer.getReadPointer(1);
   for(int i=0;i<count;++i)dest[i]=0.5f*(l[i]+r[i]);
   capturedCount.store(start+count,std::memory_order_release);
   analysisPercent.store((int)(100.0*(start+count)/captureSize));
   if(start+count>=captureSize)readyToMatch.store(true,std::memory_order_release);
  }
 }
 const bool eqEnabled=state.getRawParameterValue("enable")->load()>0.5f;
 const bool eqActive=eqEnabled && matched.load(std::memory_order_acquire);
 // All coefficient updates happen in an inactive bank on the message thread.
 // The audio thread owns filter states and crossfades for 50 ms.
 const int requested=pendingEqBank.exchange(-1,std::memory_order_acq_rel);
 if(requested>=0){
  eqFadeFrom=activeEqBank.load(std::memory_order_relaxed);
  eqFadeTo=requested;
  eqFadeFromDry=!matched.load(std::memory_order_acquire);
  eqFadeRemaining=eqFadeTotal;
  eqCrossfading.store(true,std::memory_order_release);
  matched.store(true,std::memory_order_release);
 }
 if(n<=processed.getNumSamples() && (eqActive||eqFadeRemaining>0)){
  for(int i=0;i<n;++i){
   const bool fading=eqFadeRemaining>0;
   const float cross=fading ? 1.f-(float)eqFadeRemaining/(float)eqFadeTotal : 1.f;
   const int active=activeEqBank.load(std::memory_order_relaxed);
   for(int c=0;c<2;++c){
    auto* data=buffer.getWritePointer(c);
    const float dry=data[i];
    float wet=dry;
    if(fading){
     float from=dry,to=dry;
     if(!eqFadeFromDry)for(auto& filter:eqBanks[(size_t)eqFadeFrom][(size_t)c])from=filter.processSample(from);
     for(auto& filter:eqBanks[(size_t)eqFadeTo][(size_t)c])to=filter.processSample(to);
     wet=from+(to-from)*cross;
    }else if(eqActive){
     for(auto& filter:eqBanks[(size_t)active][(size_t)c])wet=filter.processSample(wet);
    }
    // Depth is applied to the filter coefficients; do not mix dry and EQ paths.
    if(eqEnabled)data[i]=wet;
   }
   if(fading && --eqFadeRemaining==0){
    activeEqBank.store(eqFadeTo,std::memory_order_release);
    eqCrossfading.store(false,std::memory_order_release);
   }
  }
 }
 // Independent post-Match tilt EQ, first-order complementary low/high split.
 // At 0 dB both paths sum exactly to the unprocessed signal.
 const float tiltTarget=state.getRawParameterValue("tiltDb")->load();
 tiltGainSmooth.setTargetValue(tiltTarget);
 for(int i=0;i<n;++i){
  const float db=tiltGainSmooth.getNextValue();
  const float lowGain=juce::Decibels::decibelsToGain(-db);
  const float highGain=juce::Decibels::decibelsToGain(db);
  for(int c=0;c<2;++c){
   const float x=buffer.getSample(c,i);
   const float low=tiltLowCoeff*tiltLowState[(size_t)c]+(1.f-tiltLowCoeff)*x;
   tiltLowState[(size_t)c]=low;
   buffer.setSample(c,i,low*lowGain+(x-low)*highGain);
  }
 }
 // Compare the same five-second input window with the complete DSP output.
 if(listening && rmsSamples<captureSize){
  const int count=juce::jmin(n,captureSize-rmsSamples);
  for(int c=0;c<2;++c){const auto* d=buffer.getReadPointer(c);for(int i=0;i<count;++i)rmsOutputSum+=(double)d[i]*d[i];}
  rmsSamples+=count;
  if(rmsSamples>=captureSize && rmsInputSum>1.e-12 && rmsOutputSum>1.e-12){
   rmsTrim=juce::jlimit(0.25f,4.f,(float)std::sqrt(rmsInputSum/rmsOutputSum));
   savedRmsTrim.store(rmsTrim);rmsTrimSmooth.setTargetValue(rmsTrim);
  }
 }
 for(int i=0;i<n;++i){
  const float gain=rmsTrimSmooth.getNextValue();
  for(int c=0;c<2;++c)buffer.setSample(c,i,buffer.getSample(c,i)*gain);
 }
 matchOutputSmooth.setTargetValue(juce::Decibels::decibelsToGain(state.getRawParameterValue("matchOutput")->load()));
 for(int i=0;i<n;++i){const float g=matchOutputSmooth.getNextValue();for(int c=0;c<2;++c)buffer.setSample(c,i,buffer.getSample(c,i)*g);}
 const bool deessEnd=state.getRawParameterValue("deessEnd")->load()>0.5f;
 const bool mudEnd=state.getRawParameterValue("mudEnd")->load()>0.5f;
 if(!mudEnd)processMud(buffer,n);
 if(!deessEnd)processDeess(buffer,n);
 auto runAmbience=[&](){
 // Feed convolution every block to preserve tails and continuity.
 if(n<=reverbBuffer.getNumSamples()){
  for(int c=0;c<2;++c)reverbBuffer.copyFrom(c,0,buffer,c,0,n);
  juce::dsp::AudioBlock<float> wetBlock(reverbBuffer);
  auto wetSubBlock=wetBlock.getSubBlock(0,(size_t)n);
  juce::dsp::ProcessContextReplacing<float> wetContext(wetSubBlock);
  reverb.process(wetContext);
  const bool enabled=*state.getRawParameterValue("reverbEnable")>0.5f;
  const float wh=state.getRawParameterValue("wetLoCut")->load(),wl=state.getRawParameterValue("wetHiCut")->load();
  wetHPHz.setTargetValue(juce::jmax(1.f,wh));wetLPHz.setTargetValue(wl);
  wetHPMix.setTargetValue(wh>0?1.f:0.f);wetLPMix.setTargetValue(wl<20000?1.f:0.f);
  wetPolarity.setTargetValue(state.getRawParameterValue("wetInvert")->load()>0.5f?-1.f:1.f);
  reverbMix.setTargetValue(enabled?*state.getRawParameterValue("reverbMix")/100.f:0.f);
  for(int i=0;i<n;++i){
   const float w=reverbMix.getNextValue();
   const double gh=std::tan(juce::MathConstants<double>::pi*juce::jmin((double)wetHPHz.getNextValue(),rate*0.46)/rate);
   const double gl=std::tan(juce::MathConstants<double>::pi*juce::jmin((double)wetLPHz.getNextValue(),rate*0.46)/rate);
   const double hm=wetHPMix.getNextValue(),lm=wetLPMix.getNextValue(),pol=wetPolarity.getNextValue();
   for(int c=0;c<2;++c){
    auto* dst=buffer.getWritePointer(c);
    double wet=reverbBuffer.getSample(c,i);
    const double hp=wetHP[c].run(wet,gh,1.4142135623730951,true);wet+=hm*(hp-wet);
    const double lp=wetLP[c].run(wet,gl,1.4142135623730951,false);wet+=lm*(lp-wet);
    dst[i]+=w*((float)(pol*wet)-(activeAmbienceIR.load()>0?dst[i]:0.f));
   }
  }
 }

 };
 auto runCompressor=[&](){
 if(state.getRawParameterValue("insertMode")->load()>0.5f){
  compReductionDb.store(0.f);compGrVuDb.store(0.f);
  if(state.getRawParameterValue("compEnable")->load()>0.5f)processInserts(buffer);
  return;
 }
 // Two independent detectors run continuously alongside the stereo-linked
 // detector. Crossfade their gain laws over 30 ms when changing modes.
 const bool compOn=state.getRawParameterValue("compEnable")->load()>0.5f;
 const bool dualMono=state.getRawParameterValue("compMode")->load()>0.5f;
 const float inputGain=juce::Decibels::decibelsToGain(state.getRawParameterValue("compInput")->load());
 const float outputGain=juce::Decibels::decibelsToGain(state.getRawParameterValue("compOutput")->load());
 const float attackMs=juce::jlimit(0.02f,0.8f,state.getRawParameterValue("compAttack")->load());
 const float releaseMs=juce::jlimit(50.f,1100.f,state.getRawParameterValue("compRelease")->load());
 const int ratioIndex=juce::jlimit(0,3,(int)state.getRawParameterValue("compRatio")->load());
 // Behavioural feedback FET model, not a circuit-calibrated emulation.
 constexpr float ratios[]={4.f,8.f,12.f,20.f};
 constexpr float thresholds[]={-20.f,-18.f,-16.f,-14.f};
 constexpr float knees[]={6.f,4.f,2.f,1.f};
 const float ratio=ratios[ratioIndex];
 const float threshold=thresholds[ratioIndex], knee=knees[ratioIndex];
 // Four internal control steps per sample. Feedback loop gain is R-1;
 // scale attack integration by R to retain a stable closed-loop response.
 const float dt=1.f/(4.f*(float)rate);
 const float attackStep=1.f-std::exp(-dt/(attackMs*0.001f*ratio));
 const float slowStep=1.f-std::exp(-dt/0.18f);
 const float grVuAttack=std::exp(-1.f/(float)(rate*0.3));
 const float grVuRelease=std::exp(-1.f/(float)(rate*0.5));
 const auto fet=[](float x,float gr){
  const float y=x*juce::Decibels::decibelsToGain(-gr);
  const float drive=0.10f+0.20f*juce::jlimit(0.f,1.f,gr/24.f);
  return std::tanh(y*drive)/drive;
 };
 const auto updateDetector=[&](float l,float r,float& history,float& gainReduction){
  for(int sub=0;sub<4;++sub){
   const float detector=juce::jmax(std::abs(fet(l,gainReduction)),std::abs(fet(r,gainReduction)));
   const float over=juce::Decibels::gainToDecibels(juce::jmax(detector,1.e-8f),-160.f)-threshold;
   float target=0.f;
   if(over>=knee*0.5f)target=over*(ratio-1.f);
   else if(over>-knee*0.5f){const float x=over+knee*0.5f;target=x*x*(ratio-1.f)/(2.f*knee);}
   target=juce::jlimit(0.f,80.f,target);
   history+=slowStep*(gainReduction-history);
   const float releaseTime=releaseMs*0.001f*(1.f+2.f*juce::jlimit(0.f,1.f,history/18.f));
   const float releaseStep=1.f-std::exp(-dt/(releaseTime*ratio));
   gainReduction+=(target>gainReduction?attackStep:releaseStep)*(target-gainReduction);
  }
 };
 compEnableSmooth.setTargetValue(compOn?1.f:0.f);
 compModeSmooth.setTargetValue(dualMono?1.f:0.f);
 float displayGr=0.f;
 for(int i=0;i<n;++i){
  const float l=buffer.getSample(0,i),r=buffer.getSample(1,i);
  const float drivenL=l*inputGain,drivenR=r*inputGain;
  updateDetector(drivenL,drivenR,compStereoEnvelope,compStereoGainDb);
  updateDetector(drivenL,drivenL,compEnvelope[0],compGainDb[0]);
  updateDetector(drivenR,drivenR,compEnvelope[1],compGainDb[1]);
  const float modeMix=compModeSmooth.getNextValue();
  const float grL=compStereoGainDb+(compGainDb[0]-compStereoGainDb)*modeMix;
  const float grR=compStereoGainDb+(compGainDb[1]-compStereoGainDb)*modeMix;
  const float wetL=fet(drivenL,grL)*outputGain;
  const float wetR=fet(drivenR,grR)*outputGain;
  const float mix=compEnableSmooth.getNextValue();
  buffer.setSample(0,i,l+(wetL-l)*mix);
  buffer.setSample(1,i,r+(wetR-r)*mix);
  // In dual mono the single GR display shows the greater reduction.
  displayGr=juce::jmax(grL,grR)*mix;
  const float grCoeff=displayGr>compGrVuState?grVuAttack:grVuRelease;
  compGrVuState=grCoeff*compGrVuState+(1.f-grCoeff)*displayGr;
 }
 compReductionDb.store(displayGr,std::memory_order_relaxed);
 compGrVuDb.store(compGrVuState,std::memory_order_relaxed);

 };
 if(state.getRawParameterValue("moduleOrder")->load()>0.5f){runCompressor();runAmbience();}else{runAmbience();runCompressor();}
 // Sweetening EQ: minimum-phase IIR approximation of measured RedEQ
 // maximum-boost impulse responses (44.1 kHz reference).
 // Gain values are logarithmically scaled, negative controls invert dB curves.
 // Each biquad retains state; coefficients are updated without allocations.
 static constexpr double centers[sweetBands]={
  30.,48.9,79.6,129.6,211.,343.6,559.6,911.3,
  1484.1,2417.,3936.1,6410.,10438.9,17000.};
 static constexpr double bassCurve[sweetBands]={
  15.390,3.432,6.616,3.129,3.160,1.151,0.462,-0.377,
  -0.469,-0.489,-0.679,-0.738,-1.822,-6.612};
 static constexpr double trebleCurve[sweetBands]={
  -0.017,0.145,0.058,0.085,0.043,-0.094,-0.239,-0.263,
  -0.109,0.317,1.340,3.518,7.565,6.789};
 const bool sweetOn=state.getRawParameterValue("sweetEnable")->load()>0.5f;
 sweetBassSmooth.setTargetValue(sweetOn?state.getRawParameterValue("sweetBass")->load()/100.f:0.f);
 sweetTrebleSmooth.setTargetValue(sweetOn?state.getRawParameterValue("sweetTreble")->load()/100.f:0.f);
 const bool powerOn=state.getRawParameterValue("powerEnable")->load()>0.5f;
 sweetGainSmooth.setTargetValue(powerOn?state.getRawParameterValue("sweetGain")->load():0.f);
 sweetSatSmooth.setTargetValue(powerOn?state.getRawParameterValue("sweetSat")->load()/100.f:0.f);
 powerCutMix.setTargetValue(state.getRawParameterValue("powerCut")->load());powerDeltaMix.setTargetValue(state.getRawParameterValue("powerDelta")->load());
 const float cutCoeff=std::exp(-juce::MathConstants<float>::twoPi*250.f/(float)rate);
 const float paramFreq=state.getRawParameterValue("sweetFreq")->load();
 const float paramQ=state.getRawParameterValue("sweetQ")->load();
 for(int i=0;i<n;++i){
  const float bass=sweetBassSmooth.getNextValue(),treble=sweetTrebleSmooth.getNextValue();
  const float gain=sweetGainSmooth.getNextValue(),sat=sweetSatSmooth.getNextValue(),cut=powerCutMix.getNextValue(),deltaMix=powerDeltaMix.getNextValue();
  // 32-sample coefficient ramp; filter states never reset during automation.
  if((i&31)==0){
   for(int c=0;c<2;++c){
    for(int b=0;b<sweetBands;++b){
     sweetBass[(size_t)c][(size_t)b].setPeak(rate,centers[b],0.8,bassCurve[b]*bass);
     sweetTreble[(size_t)c][(size_t)b].setPeak(rate,centers[b],0.8,trebleCurve[b]*treble*1.3);
    }
    sweetParam[(size_t)c].setPeak(rate,paramFreq,paramQ,gain);
   }
  }
  for(int c=0;c<2;++c){
   float x=buffer.getSample(c,i);
   for(auto& f:sweetBass[(size_t)c])x=f.process(x);
   for(auto& f:sweetTreble[(size_t)c])x=f.process(x);
   powerLow[c]=cutCoeff*powerLow[c]+(1.f-cutCoeff)*x;
   const float dryLow=cut*powerLow[c], high=x-dryLow;
   const float eq=sweetParam[(size_t)c].process(high), diff=eq-high;
   const auto shape=[](float v){return std::tanh(2.5f*v)/std::tanh(2.5f);};
   x=dryLow+eq+sat*((1.f-deltaMix)*(shape(eq)-eq)+deltaMix*(shape(diff)-diff));
   buffer.setSample(c,i,x);
  }
 }
 if(mudEnd)processMud(buffer,n);
 if(deessEnd)processDeess(buffer,n);
 globalOutputSmooth.setTargetValue(juce::Decibels::decibelsToGain(state.getRawParameterValue("globalOutput")->load()));
 bypassSmooth.setTargetValue(state.getRawParameterValue("globalBypass")->load()>0.5f?1.f:0.f);
 for(int i=0;i<n;++i){
 const float g=globalOutputSmooth.getNextValue(),b=bypassSmooth.getNextValue();
 const bool measure=canBypass&&autoRemaining>0&&autoSettle==0&&b<0.001f;
 for(int c=0;c<2;++c){const float wet=g*buffer.getSample(c,i);const float dry=canBypass?bypassDry.getSample(c,i):wet;
 if(measure){autoIn+=(double)dry*dry;autoOut+=(double)wet*wet;}
 buffer.setSample(c,i,wet+(dry-wet)*b);}
 if(autoSettle>0)--autoSettle;
 if(measure&&--autoRemaining==0){
 if(autoIn>1.e-9&&autoOut>1.e-9){autoGainCorrection.store((float)(10.0*std::log10(autoIn/autoOut)));autoGainStatus.store(2);}
 else autoGainStatus.store(3);
 }
 if(b>0.001f&&autoRemaining>0){autoRemaining=0;autoGainStatus.store(3);}
 }
 // VU-style RMS bar: 300 ms power-domain integration.
 // Numeric RMS: cumulative energy average since RESET.
 // Numeric PEAK: maximum absolute sample since RESET.
 const auto reset=metersResetGeneration.load(std::memory_order_acquire);
 if(reset!=metersAppliedGeneration){
  metersAppliedGeneration=reset;
  meterInputPower=0.0;meterOutputPower=0.0;
  meterInputEnergy=0.0;meterOutputEnergy=0.0;meterFrames=0;
  meterInputMax=0.f;meterOutputMax=0.f;
 }
 double outputPowerBlock=0.0,outputPeakBlock=0.0;
 for(int c=0;c<2;++c){
  const auto* d=buffer.getReadPointer(c);
  for(int i=0;i<n;++i){
   outputPowerBlock+=(double)d[i]*d[i];
   outputPeakBlock=juce::jmax(outputPeakBlock,(double)std::abs(d[i]));
  }
 }
 const double alpha=std::exp(-(double)n/(rate*0.3));
 const double inPower=inputPowerBlock/juce::jmax(1,2*n);
 const double outPower=outputPowerBlock/juce::jmax(1,2*n);
 meterInputPower=alpha*meterInputPower+(1.0-alpha)*inPower;
 meterOutputPower=alpha*meterOutputPower+(1.0-alpha)*outPower;
 inputVuDb.store(juce::Decibels::gainToDecibels((float)std::sqrt(meterInputPower),-100.f));
 outputVuDb.store(juce::Decibels::gainToDecibels((float)std::sqrt(meterOutputPower),-100.f));
 meterInputEnergy+=inputPowerBlock;meterOutputEnergy+=outputPowerBlock;
 meterFrames+=(juce::uint64)n;
 meterInputMax=juce::jmax(meterInputMax,(float)inputPeakBlock);
 meterOutputMax=juce::jmax(meterOutputMax,(float)outputPeakBlock);
 const double denom=juce::jmax(1.0,2.0*(double)meterFrames);
 inputPeakDb.store(juce::Decibels::gainToDecibels(meterInputMax,-100.f));
 outputPeakDb.store(juce::Decibels::gainToDecibels(meterOutputMax,-100.f));
 inputRmsDb.store(juce::Decibels::gainToDecibels((float)std::sqrt(meterInputEnergy/denom),-100.f));
 outputRmsDb.store(juce::Decibels::gainToDecibels((float)std::sqrt(meterOutputEnergy/denom),-100.f));
}
void DrumBusProcessor::loadScaledReverb(float amount,int ir){
 const double factor=amount<0.f?1.0+0.006*(double)amount:1.0+0.01*(double)amount;
 juce::WavAudioFormat wav;
 const void* data=BinaryData::LexRoom1_wav; size_t bytes=BinaryData::LexRoom1_wavSize;
 if(ir==1){data=BinaryData::LM18_Distance_V2_01_Not_Near_wav;bytes=BinaryData::LM18_Distance_V2_01_Not_Near_wavSize;}
 if(ir==2){data=BinaryData::LM18_Distance_V2_02_5m_wav;bytes=BinaryData::LM18_Distance_V2_02_5m_wavSize;}
 if(ir==3){data=BinaryData::LM18_Distance_V2_03_15m_wav;bytes=BinaryData::LM18_Distance_V2_03_15m_wavSize;}
 auto stream=std::make_unique<juce::MemoryInputStream>(data,bytes,false);
 std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(stream.release(),true));
 if(!reader||reader->lengthInSamples<2||reader->numChannels<1)return;
 const int original=(int)reader->lengthInSamples;
 const int channels=juce::jmin(2,(int)reader->numChannels);
 juce::AudioBuffer<float> source(channels,original);
 if(!reader->read(&source,0,original,0,true,true))return;
 activeAmbienceIR.store(ir);
 const int length=juce::jmax(2,(int)std::lround(original*factor));
 juce::AudioBuffer<float> scaled(channels,length);
 for(int c=0;c<channels;++c){
  const float* in=source.getReadPointer(c);
  float* out=scaled.getWritePointer(c);
  for(int i=0;i<length;++i){
   const double at=(double)i/factor;
   const int a=juce::jlimit(0,original-1,(int)at);
   const int b=juce::jmin(a+1,original-1);
   out[i]=in[a]+(in[b]-in[a])*(float)(at-a);
  }
 }
 // Normalize the IR by its L2 energy instead of the sum of absolute taps.
 // The 0.35 target is deliberately conservative and limits excessive wet level.
 double maxEnergy=0.0;
 double totalEnergy=0.0;
 for(int c=0;c<channels;++c){
  double energy=0.0;
  const float* taps=scaled.getReadPointer(c);
  for(int i=0;i<length;++i)energy+=(double)taps[i]*(double)taps[i];
  maxEnergy=juce::jmax(maxEnergy,energy);
  totalEnergy+=energy;
 }
 if(ir==0 && maxEnergy>1.e-18){
  const float scale=(float)juce::jmin(4.0,0.35/std::sqrt(maxEnergy));
  scaled.applyGain(scale);
 }else if(ir!=0 && totalEnergy>1.e-18){
  // Unity expected stereo RMS gain for white noise; common gain preserves stereo balance.
  scaled.applyGain((float)std::sqrt((double)channels/totalEnergy));
 }
 reverb.loadImpulseResponse(std::move(scaled),reader->sampleRate,
  channels==2?juce::dsp::Convolution::Stereo::yes:juce::dsp::Convolution::Stereo::no,
  juce::dsp::Convolution::Trim::no,juce::dsp::Convolution::Normalise::no);
}
void DrumBusProcessor::timerCallback(){
 restoreInserts();
 updateInsertLatency();
 if(autoEqResetRequested.load())return;
 if(autoGainStatus.load()==2){
 if(auto* p=state.getParameter("globalOutput")){
 const float db=juce::jlimit(-24.f,24.f,state.getRawParameterValue("globalOutput")->load()+autoGainCorrection.load());
 p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(db));p->endChangeGesture();
 }
 resetMeters();autoGainStatus.store(0);
 }
 const float length=*state.getRawParameterValue("reverbLength");
 const int ir=(int)state.getRawParameterValue("ambienceIR")->load();
 if(ir!=lastAmbienceIR || length!=lastReverbLength){loadScaledReverb(length,ir);lastReverbLength=length;lastAmbienceIR=ir;}

 if(!readyToMatch.load(std::memory_order_acquire) && (eqCrossfading.load(std::memory_order_acquire)||pendingEqBank.load(std::memory_order_acquire)>=0))return;
 if(!readyToMatch.exchange(false)){
  const float strength=*state.getRawParameterValue("strength");
  if(matched.load(std::memory_order_acquire) && strength!=lastStrength){
   lastStrength=strength;
   buildMatch();
  }
  return;
 }
 lastStrength=*state.getRawParameterValue("strength");
 buildMatch();
 // Toggle analyse off through the host-visible parameter; next listen activation
 // should reset the capture explicitly in a later revision.
 if(auto* p=state.getParameter("listen"))p->setValueNotifyingHost(0.f);
}
void DrumBusProcessor::buildMatch(){
 if(eqCrossfading.load(std::memory_order_acquire)||pendingEqBank.load(std::memory_order_acquire)>=0)return;
 input.fill(0.0);
 int frames=0;
 const int total=capturedCount.load(std::memory_order_acquire);
 for(int offset=0;offset+fftSize<=total;offset+=fftSize/2){
  analyseFrame(captured.getReadPointer(0)+offset,input);
  ++frames;
 }
 if(frames==0){juce::SpinLock::ScopedLockType lock(eqLock);if(!savedInputValid)return;input=savedInputSpectrum;frames=1;}
 // Normalize log spectra to their mean shape. Reject bands with no signal.
 std::array<double,bands> difference{};
 double meanDifference=0.0;
 int valid=0;
 const auto custom=getCustomReference();
 for(int b=0;b<bands;++b){
  static constexpr double kick[bands]={0,23012.9065,32819.5178,35458.2654,26686.1657,11125.1213,3256.435,743.716831,141.200481,10.348433,0.722451404,0.0844357813,0.186910321,0.209860175,0.0959276594,0.30783821,1.65221533,1.80850578,1.18414835,2.32944816,2.58425288,3.29470917,2.30675385,1.99919547,0.781651875,0.236490893,0.0746061171,0.0110440436,0.000756105168,0.000180178174};
 static constexpr double snare[bands]={0,113.624411,73.7842233,54.5881284,109.748497,151.193458,256.216145,1815.51756,9812.83495,25163.8605,5565.03947,725.568563,390.170151,92.4212617,34.2767278,53.7171839,56.772181,39.9345564,23.0461627,18.9568403,24.5689212,39.8536711,38.694818,36.03272,25.4426527,11.6317847,3.90032822,1.3724013,0.270843731,0.0251365024};
 static constexpr double hihat[bands]={0,0.4697710434,0.4601157151,0.5904313398,0.4969907782,0.5113720115,0.4879544734,0.8925083351,4.229646169,14.7422889,23.89335588,52.50948979,76.28381982,75.74426331,89.7419121,92.54752436,52.46289473,45.5052884,77.42929255,51.8383674,56.76891944,67.4743989,121.5964745,194.2611981,256.8750435,313.4665997,224.5458618,108.3832643,42.11275357,4.6240953};
 static constexpr double toms[bands]={0,346.6493907,1319.825646,9641.232224,48678.20441,46347.76528,14747.23576,4183.488992,2601.295736,1046.719957,204.016777,148.684573,65.57174441,22.196884,24.97083969,21.7179861,8.00882968,9.487070391,9.307574722,6.146754879,4.514937824,3.490293198,4.739417105,3.57446419,3.490295672,1.776236364,0.7882059859,0.2167561661,0.02783932883,0.002906271852};
 static constexpr double ag1[bands]={0,120.633923,116.4780483,104.9934323,1078.894872,6092.11723,10622.03878,6869.090982,4839.318629,3424.854185,1482.649561,746.5671287,488.1213624,351.3301331,288.4755603,209.7665001,161.9956189,106.6341003,63.18390449,36.9321727,11.19774644,6.572940087,4.519531705,2.323714627,1.317464858,0.8386046698,0.4850015981,0.3518215452,0.1457702117,0.01487883461};
 static constexpr double pno1[bands]={0,47.7168450378,36.1250758573,37.3492321064,203.474131809,722.506061441,1270.65555011,3131.72294484,1985.69705624,1774.26101891,2870.99857609,3067.59892725,2316.86466743,2297.28687405,1463.34405545,530.846626301,278.184669355,113.141554516,42.0198988911,14.797440104,5.19717264327,1.72160610622,0.395328961031,0.099266406509,0.0254342219082,0.00772542835273,0.00302929667953,0.00116259660741,0.000688697011566,0.000614431593894};
 const int refType=(int)state.getRawParameterValue("referenceType")->load();

 const double ref=refType==1?kick[b]:refType==2?snare[b]:refType==3?hihat[b]:refType==4?toms[b]:refType==5?ag1[b]:refType==6?pno1[b]:refType==7&&custom.valid?custom.power[(size_t)b]:reference[(size_t)b];
  const double in=input[(size_t)b]/frames;
  if(ref>1.e-12 && in>1.e-12){
   difference[(size_t)b]=10.0*std::log10(ref/in);
   meanDifference+=difference[(size_t)b];
   ++valid;
  }
 }
 if(valid<10){matched.store(false);return;}
 meanDifference/=valid;
 for(int b=0;b<bands;++b)difference[(size_t)b]-=meanDifference;
 // Five-band triangular smoothing avoids sharp spectral spikes.
 std::array<float,bands> gains{};
 for(int b=0;b<bands;++b){
  double weighted=0.0,weights=0.0;
  for(int d=-2;d<=2;++d){
   const int j=b+d;
   if(j>=0 && j<bands){
    const double w=3-std::abs(d);
    weighted+=w*difference[(size_t)j];
    weights+=w;
   }
  }
  // User-controlled match depth: default 35% reproduces V0.6 except where V0.6 capped at 12 dB.
  const float depth=juce::jlimit(0.f,1.f,*state.getRawParameterValue("strength")/100.f);
  gains[(size_t)b]=juce::jlimit(-30.f,30.f,(float)(depth*weighted/weights));
 }
 // Do not subtract the largest narrow-band boost from the entire signal.
 // Keep unity output trim; the host must retain sufficient headroom.
 const float newOutputGain=1.f;
 const int next=1-activeEqBank.load(std::memory_order_acquire);
 // The inactive bank is not accessed by the audio thread outside a fade.
 juce::SpinLock::ScopedLockType lock(eqLock);
 for(int b=0;b<bands;++b){
  const double f=25.0*std::pow(20000.0/25.0,(b+0.5)/(double)bands);
  frequencies[b]=f;
  const float center=(float)juce::jmin(f,rate*0.46);
  auto coeff=juce::dsp::IIR::Coefficients<float>::makePeakFilter(
   rate,center,4.0f,juce::Decibels::decibelsToGain(gains[(size_t)b]));
  for(int c=0;c<2;++c)*eqBanks[(size_t)next][(size_t)c][(size_t)b].coefficients=*coeff;
 }
 for(auto& channel:eqBanks[(size_t)next])for(auto& filter:channel)filter.reset();
 eqOutputGain=newOutputGain;
 for(int b=0;b<bands;++b)savedInputSpectrum[b]=input[b]/frames;
 savedInputValid=true;
 savedMatchGains=gains;
 savedMatchValid=true;
 pendingEqBank.store(next,std::memory_order_release);
}

bool DrumBusProcessor::getEqResponse(EqResponse& response){
 if(!matched.load(std::memory_order_acquire)&&pendingEqBank.load(std::memory_order_acquire)<0){
  response.fill(0.f);
  return true;
 }
 juce::SpinLock::ScopedTryLockType lock(eqLock);
 // Never overwrite the last valid curve if the EQ is being rebuilt.
 if(!lock.isLocked())return false;
 const bool enabled=state.getRawParameterValue("enable")->load()>0.5f;
 if(!enabled){
  response.fill(0.f);
  return true;
 }
 EqResponse nextResponse{};
 const double nyquist=rate*0.5;
 for(int i=0;i<eqDisplayPoints;++i){
  const double hz=20.0*std::pow(1000.0,(double)i/(eqDisplayPoints-1));
  if(hz>=nyquist){nextResponse[(size_t)i]=0.f;continue;}
  double magnitude=1.0;
  const int pending=pendingEqBank.load(std::memory_order_acquire);
  for(const auto& filter:eqBanks[(size_t)(pending>=0?pending:activeEqBank.load(std::memory_order_acquire))][0]){
   magnitude*=filter.coefficients->getMagnitudeForFrequency(hz,rate);
  }
  // Serial match EQ magnitude, excluding time-varying RMS level trim.
  nextResponse[(size_t)i]=(float)juce::jlimit(-60.0,60.0,20.0*std::log10(juce::jmax(1.e-9,magnitude)));
 }
 response=nextResponse;
 return true;
}
void DrumBusProcessor::restoreSavedMatch(){
 juce::SpinLock::ScopedLockType lock(eqLock);
 if(!savedMatchValid)return;
 // Prepare the inactive bank. The audio thread activates it via the
 // existing 50 ms crossfade, without depending on a GUI timer.
 const int next=1-activeEqBank.load(std::memory_order_acquire);
 for(int b=0;b<bands;++b){
  const double f=25.0*std::pow(20000.0/25.0,(b+0.5)/(double)bands);
  frequencies[(size_t)b]=f;
  auto coeff=juce::dsp::IIR::Coefficients<float>::makePeakFilter(
   rate,(float)juce::jmin(f,rate*0.46),4.0f,
   juce::Decibels::decibelsToGain(savedMatchGains[(size_t)b]));
  for(int c=0;c<2;++c)
   *eqBanks[(size_t)next][(size_t)c][(size_t)b].coefficients=*coeff;
 }
 for(auto& channel:eqBanks[(size_t)next])
  for(auto& filter:channel)filter.reset();
 pendingEqBank.store(next,std::memory_order_release);
 analysisPercent.store(100);
}
DrumBusProcessor::CustomReference DrumBusProcessor::analyseCustomFile(const juce::File& file){
 CustomReference result;
 juce::AudioFormatManager formats;formats.registerBasicFormats();
 std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
 if(!reader||reader->sampleRate<=0||reader->lengthInSamples<=0)return result;
 juce::dsp::FFT transform(fftOrder);
 juce::AudioBuffer<float> audio(2,fftSize);
 std::array<float,fftSize*2> data{};
 std::array<int,bands> counts{};
 const int channels=juce::jmin(2,(int)reader->numChannels);
 if(channels<1)return result;
 double frames=0;
 for(juce::int64 offset=0;offset<reader->lengthInSamples;offset+=fftSize/2){
  if(auto* thread=juce::Thread::getCurrentThread())if(thread->threadShouldExit())return {};
  audio.clear();
  const int length=(int)juce::jmin((juce::int64)fftSize,reader->lengthInSamples-offset);
  if(!reader->read(&audio,0,length,offset,true,true))return {};
  for(int c=0;c<channels;++c){
   data.fill(0);counts.fill(0);std::array<double,bands> power{};
   for(int i=0;i<fftSize;++i)data[i]=audio.getSample(c,i)*(0.5f-0.5f*std::cos(juce::MathConstants<float>::twoPi*i/(fftSize-1)));
   transform.performRealOnlyForwardTransform(data.data());
   for(int i=1;i<fftSize/2;++i){
    const double hz=i*reader->sampleRate/fftSize;if(hz<25||hz>20000)continue;
    const int b=juce::jlimit(0,bands-1,(int)(bands*std::log(hz/25)/std::log(20000.0/25)));
    const double re=data[2*i],im=data[2*i+1];power[b]+=re*re+im*im;++counts[b];
   }
   for(int b=0;b<bands;++b)if(counts[b])result.power[b]+=power[b]/counts[b];
   ++frames;
  }
 }
 double sum=0;for(auto& v:result.power){v/=juce::jmax(1.0,frames);sum+=v;}
 result.valid=std::isfinite(sum)&&sum>1.e-12;result.name=file.getFileName();return result;
}
void DrumBusProcessor::setCustomReference(const CustomReference& ref){
 if(!ref.valid)return;
 resetAutoEq();
 {juce::SpinLock::ScopedLockType lock(eqLock);customReference=ref;}
 if(auto* p=state.getParameter("referenceType")){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(7.f));p->endChangeGesture();}
}
DrumBusProcessor::CustomReference DrumBusProcessor::getCustomReference(){
 juce::SpinLock::ScopedLockType lock(eqLock);return customReference;
}
void DrumBusProcessor::getStateInformation(juce::MemoryBlock& out){
 auto xml=state.copyState().createXml();
 {
  juce::SpinLock::ScopedLockType lock(eqLock);
  while(auto* old=xml->getChildByName("CUSTOM_REFERENCE"))xml->removeChildElement(old,true);
  auto* cr=xml->createNewChildElement("CUSTOM_REFERENCE");cr->setAttribute("valid",customReference.valid);cr->setAttribute("name",customReference.name);
  if(customReference.valid)for(int b=0;b<bands;++b)cr->setAttribute("band"+juce::String(b),customReference.power[b]);
  while(auto* old=xml->getChildByName("MATCH_EQ_SNAPSHOT"))xml->removeChildElement(old,true);
  auto* eqState=xml->createNewChildElement("MATCH_EQ_SNAPSHOT");
  eqState->setAttribute("rmsTrim",(double)savedRmsTrim.load());
  eqState->setAttribute("inputValid",savedInputValid);
  if(savedInputValid)for(int b=0;b<bands;++b)eqState->setAttribute("input"+juce::String(b),savedInputSpectrum[b]);
  eqState->setAttribute("valid",savedMatchValid);
  if(savedMatchValid)
   for(int b=0;b<bands;++b)
    eqState->setAttribute("band"+juce::String(b),(double)savedMatchGains[(size_t)b]);
 }
 while(auto* old=xml->getChildByName("VST_INSERTS"))xml->removeChildElement(old,true);
 {
  juce::ScopedLock pendingLock(insertRestoreLock);
  if(pendingInsertRestore)xml->addChildElement(new juce::XmlElement(*pendingInsertRestore));
  else {
   auto* chain=xml->createNewChildElement("VST_INSERTS");
   juce::ScopedLock lock(insertLock);
   for(int i=0;i<4;++i){
    auto& slot=inserts[i];if(!slot.instance)continue;
    auto* entry=chain->createNewChildElement("SLOT");
    entry->setAttribute("index",i);entry->setAttribute("bypass",slot.bypass);
    entry->addChildElement(slot.description.createXml().release());
    juce::MemoryBlock data;slot.instance->getStateInformation(data);
    entry->setAttribute("state",data.toBase64Encoding());
   }
  }
 }
 copyXmlToBinary(*xml,out);
}
void DrumBusProcessor::setStateInformation(const void* d,int n){
 auto xml=getXmlFromBinary(d,n);
 if(!xml||!xml->hasTagName(state.state.getType()))return;
 auto restoredState=juce::ValueTree::fromXml(*xml);
 bool hasPower=false; float oldSweet=0.f;
 for(int i=0;i<restoredState.getNumChildren();++i){auto child=restoredState.getChild(i);if(child.getProperty("id").toString()=="powerEnable")hasPower=true;if(child.getProperty("id").toString()=="sweetEnable")oldSweet=(float)child.getProperty("value");}
 for(int i=restoredState.getNumChildren()-1;i>=0;--i){auto child=restoredState.getChild(i);if(child.hasType("MATCH_EQ_SNAPSHOT")||child.hasType("CUSTOM_REFERENCE")||child.hasType("VST_INSERTS"))restoredState.removeChild(i,nullptr);else if(child.getProperty("id").toString()=="listen")child.setProperty("value",0.f,nullptr);}
 {juce::ScopedLock lock(insertRestoreLock);
  if(auto* chain=xml->getChildByName("VST_INSERTS"))pendingInsertRestore=std::make_unique<juce::XmlElement>(*chain);
  else pendingInsertRestore=std::make_unique<juce::XmlElement>("VST_INSERTS");
 }
 state.replaceState(restoredState);
 if(auto* p=state.getParameter("listen"))p->setValueNotifyingHost(0.f);
 readyToMatch.store(false);
 if(!hasPower)if(auto* p=state.getParameter("powerEnable"))p->setValueNotifyingHost(oldSweet>0.5f?1.f:0.f);
 {
  juce::SpinLock::ScopedLockType lock(eqLock);
  customReference={};
  if(auto* cr=xml->getChildByName("CUSTOM_REFERENCE")){
   customReference.valid=cr->getBoolAttribute("valid");customReference.name=cr->getStringAttribute("name");
   double sum=0;for(int b=0;b<bands;++b){double v=cr->getDoubleAttribute("band"+juce::String(b),-1);if(!std::isfinite(v)||v<0){customReference.valid=false;break;}customReference.power[b]=v;sum+=v;}
   if(!std::isfinite(sum)||sum<=0)customReference.valid=false;
  }
  savedMatchValid=false;savedInputValid=false;savedRmsTrim.store(1.f);
  if(const auto* eqState=xml->getChildByName("MATCH_EQ_SNAPSHOT")){
   const double trim=eqState->getDoubleAttribute("rmsTrim",1.0);
   if(std::isfinite(trim))savedRmsTrim.store((float)juce::jlimit(0.25,4.0,trim));
   savedInputValid=eqState->getBoolAttribute("inputValid",false);
   if(savedInputValid)for(int b=0;b<bands;++b){double v=eqState->getDoubleAttribute("input"+juce::String(b),-1);if(!std::isfinite(v)||v<0){savedInputValid=false;break;}savedInputSpectrum[b]=v;}
   if(eqState->getBoolAttribute("valid",false)){
    bool valid=true;
    std::array<float,bands> restored{};
    for(int b=0;b<bands;++b){
     const auto name="band"+juce::String(b);
     if(!eqState->hasAttribute(name)){valid=false;break;}
     const double value=eqState->getDoubleAttribute(name);
     if(!std::isfinite(value)||value<-30.0||value>30.0){valid=false;break;}
     restored[(size_t)b]=(float)value;
    }
    if(valid){savedMatchGains=restored;savedMatchValid=true;}
   }
  }
 }
 restoreRmsRequested.store(true);
 lastStrength=state.getRawParameterValue("strength")->load();
 if(savedMatchValid)restoreSavedMatch();
 else{
  matched.store(false,std::memory_order_release);
  pendingEqBank.store(-1,std::memory_order_release);
 }
}
juce::AudioProcessorEditor* DrumBusProcessor::createEditor(){return new DrumBusEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new DrumBusProcessor();}

void DrumBusProcessor::processMud(juce::AudioBuffer<float>& buffer,int n){
 auto p=[&](const char* id){return (double)state.getRawParameterValue(id)->load();};
 const bool on=p("mudOn")>0.5,dual=p("mudDual")>0.5,listen=p("mudListen")>0.5,delta=p("mudDelta")>0.5;
 const double lp=juce::jmin(p("mudLP"),rate*0.46),hp=juce::jmin(p("mudHP"),lp*0.98);
 const double gh=std::tan(juce::MathConstants<double>::pi*hp/rate),gl=std::tan(juce::MathConstants<double>::pi*lp/rate);
 const double threshold=p("mudThreshold"),range=p("mudRange"),att=p("mudAttack"),rel=p("mudRelease");
 const double a=att<=0?0:std::exp(-1000/(rate*att)),r=std::exp(-1000/(rate*rel)),smooth=std::exp(-1000/(rate*3)),fade=std::exp(-1000/(rate*5));
 for(int i=0;i<n;++i){
  double x[2]{},bp[2]{},target[2]{};
  mudMix=fade*mudMix+(1-fade)*(on?1.0:0.0);
  for(int c=0;c<2;++c){auto& d=mud[c];x[c]=buffer.getSample(c,i);double y=x[c];
   y=d.filter[0].run(y,gh,1.847759065,true);y=d.filter[1].run(y,gh,0.765366865,true);
   y=d.filter[2].run(y,gl,1.847759065,false);y=d.filter[3].run(y,gl,0.765366865,false);
   bp[c]=y;double rest=x[c]-y;d.power=smooth*d.power+(1-smooth)*y*y;d.rest=smooth*d.rest+(1-smooth)*rest*rest;
   target[c]=on&&d.power>1e-8?juce::jlimit(0.0,range,10*std::log10((d.power+1e-15)/(d.rest+1e-15))-threshold):0;
  }
  if(!dual){target[0]=target[1]=juce::jmax(target[0],target[1]);mud[0].gain=mud[1].gain=juce::jmax(mud[0].gain,mud[1].gain);}
  for(int c=0;c<2;++c){auto& d=mud[c];double k=target[c]>d.gain?a:r;d.gain=k*d.gain+(1-k)*target[c];double removed=bp[c]*(1-std::pow(10.0,-d.gain/20));double wet=listen?bp[c]:delta?removed:x[c]-removed;buffer.setSample(c,i,(float)(x[c]+mudMix*(wet-x[c])));}
 }
 for(int c=0;c<2;++c)mudGR[c].store(on?(float)mud[c].gain:0.f);
}
void DrumBusProcessor::processDeess(juce::AudioBuffer<float>& buffer,int n){
 if(state.getRawParameterValue("deessSection")->load()<0.5f){deess={};for(auto& band:deessGR)for(auto& v:band)v.store(0);return;}
 const bool dual=state.getRawParameterValue("deessDual")->load()>0.5f;
 for(int b=0;b<2;++b){
 const auto prefix=juce::String("ds")+juce::String(b);
 auto p=[&](const char* id){return state.getRawParameterValue(prefix+id)->load();};
 const double g=std::tan(juce::MathConstants<double>::pi*juce::jmin((double)p("Freq"),rate*0.46)/rate),k=1.0/p("Q"),a=1.0/(1.0+g*(g+k));
 const double attack=std::exp(-1000.0/(rate*p("Attack"))),release=std::exp(-1000.0/(rate*p("Release"))),smooth=std::exp(-1.0/(rate*0.003));
 const double sens=p("Sens"),range=p("Range");const bool on=p("On")>0.5f,listen=p("Listen")>0.5f,delta=p("Delta")>0.5f;
 for(int i=0;i<n;++i){
 double x[2],bp[2],target[2];
 for(int c=0;c<2;++c){auto& d=deess[b][c];x[c]=buffer.getSample(c,i);const double v=a*(d.band+g*(x[c]-d.low)),l=d.low+g*v;d.band=2*v-d.band;d.low=2*l-d.low;bp[c]=k*v;const double rest=x[c]-bp[c];d.power=smooth*d.power+(1-smooth)*bp[c]*bp[c];d.rest=smooth*d.rest+(1-smooth)*rest*rest;target[c]=on&&d.power>1e-8?juce::jlimit(0.0,range,10*std::log10((d.power+1e-15)/(d.rest+1e-15))-sens):0.0;}
 if(!dual){target[0]=target[1]=juce::jmax(target[0],target[1]);deess[b][0].gain=deess[b][1].gain=juce::jmax(deess[b][0].gain,deess[b][1].gain);}
 for(int c=0;c<2;++c){auto& d=deess[b][c];const double coeff=target[c]>d.gain?attack:release;d.gain=coeff*d.gain+(1-coeff)*target[c];const double removed=bp[c]*(1-std::pow(10.0,-d.gain/20));buffer.setSample(c,i,(float)(listen?bp[c]:delta?removed:x[c]-removed));}
 }
 for(int c=0;c<2;++c)deessGR[b][c].store((float)deess[b][c].gain);
 }
}

void DrumBusProcessor::resetAutoEq(){
 for(const char* id:{"listen","tiltDb","matchOutput","strength","enable"}){
  if(auto* p=state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->getDefaultValue());p->endChangeGesture();}
 }
 {juce::SpinLock::ScopedLockType lock(eqLock);savedMatchValid=false;savedInputValid=false;savedRmsTrim.store(1.f);savedMatchGains.fill(0.f);}
 pendingEqBank.store(-1);readyToMatch.store(false);matched.store(false);analysisPercent.store(0);autoEqResetRequested.store(true);
}
void DrumBusProcessor::resetPlugin(){
 for(auto* p:getParameters()){p->beginChangeGesture();p->setValueNotifyingHost(p->getDefaultValue());p->endChangeGesture();}
 {juce::SpinLock::ScopedLockType lock(eqLock);savedMatchValid=false;savedInputValid=false;savedRmsTrim.store(1.f);savedMatchGains.fill(0.f);}
 readyToMatch.store(false);matched.store(false);resetRequested.store(true);resetMeters();
}

void DrumBusProcessor::processInserts(juce::AudioBuffer<float>& buffer){
 juce::ScopedTryLock lock(insertLock);
 if(!lock.isLocked())return;
 for(auto& slot:inserts){
  if(slot.instance&&!slot.bypass){
   insertMidi.clear();
   slot.instance->processBlock(buffer,insertMidi);
  }
 }
}

juce::Array<juce::PluginDescription> DrumBusProcessor::scanInserts(){
 juce::Array<juce::PluginDescription> result;
 auto* format=insertFormats.getFormat(0);
 if(!format)return result;
 for(auto& file:format->searchPathsForPlugins(format->getDefaultLocationsToSearch(),true,false)){
  if(file.containsIgnoreCase("BALLPARK")||file.containsIgnoreCase("DrumBus"))continue;
  juce::OwnedArray<juce::PluginDescription> found;
  format->findAllTypesForFile(found,file);
  for(auto* d:found)if(!d->isInstrument&&d->numInputChannels>=2&&d->numOutputChannels>=2)result.add(*d);
 }
 return result;
}
bool DrumBusProcessor::loadInsert(int index,const juce::PluginDescription& description,juce::String& error){
 if(index<0||index>=4||description.isInstrument||description.name.containsIgnoreCase("BALLPARK")){error="Unsupported insert";return false;}
 auto instance=insertFormats.createPluginInstance(description,rate,juce::jmax(1,insertBlockSize),error);
 if(!instance)return false;
 instance->disableNonMainBuses();
 auto layout=instance->getBusesLayout();
 if(layout.inputBuses.isEmpty()||layout.outputBuses.isEmpty()){error="Stereo effect required";return false;}
 layout.inputBuses.set(0,juce::AudioChannelSet::stereo());
 layout.outputBuses.set(0,juce::AudioChannelSet::stereo());
 if(!instance->setBusesLayout(layout)){error="Stereo layout unsupported";return false;}
 instance->prepareToPlay(rate,juce::jmax(1,insertBlockSize));
 std::unique_ptr<juce::AudioPluginInstance> old;
 {juce::ScopedLock lock(insertLock);auto& slot=inserts[(size_t)index];old=std::move(slot.instance);slot.instance=std::move(instance);slot.description=description;slot.bypass=false;}
 if(old)old->releaseResources();
 return true;
}
void DrumBusProcessor::removeInsert(int index){
 if(index<0||index>=4)return;
 std::unique_ptr<juce::AudioPluginInstance> old;
 {juce::ScopedLock lock(insertLock);auto& slot=inserts[(size_t)index];old=std::move(slot.instance);slot.description={};slot.bypass=false;}
 if(old)old->releaseResources();
}

void DrumBusProcessor::restoreInserts(){
 std::unique_ptr<juce::XmlElement> chain;
 {juce::ScopedLock lock(insertRestoreLock);if(insertBlockSize<=0)return;chain=std::move(pendingInsertRestore);}
 if(!chain)return;
 // Do not replace instances while their native editor is owned by an open BALLPARK editor.
 bool editorOpen=false;
 {juce::ScopedLock lock(insertLock);for(auto& slot:inserts)if(slot.instance&&slot.instance->getActiveEditor())editorOpen=true;}
 if(editorOpen){juce::ScopedLock pendingLock(insertRestoreLock);if(!pendingInsertRestore)pendingInsertRestore=std::move(chain);return;}
 for(int i=0;i<4;++i)removeInsert(i);
 for(auto* entry:chain->getChildIterator()){
  int i=entry->getIntAttribute("index",-1);
  if(i<0||i>=4)continue;
  auto* desc=entry->getFirstChildElement();
  juce::PluginDescription description;
  if(!desc||!description.loadFromXml(*desc))continue;
  juce::String error;
  if(!loadInsert(i,description,error))continue;
  juce::MemoryBlock data;
  data.fromBase64Encoding(entry->getStringAttribute("state"));
  juce::ScopedLock lock(insertLock);
  auto& slot=inserts[i];
  if(slot.instance&&data.getSize()>0)slot.instance->setStateInformation(data.getData(),(int)data.getSize());
  slot.bypass=entry->getBoolAttribute("bypass");
 }
}

void DrumBusProcessor::updateInsertLatency(){
 int64_t total=0;
 if(state.getRawParameterValue("insertMode")->load()>0.5f&&state.getRawParameterValue("compEnable")->load()>0.5f){
  juce::ScopedTryLock lock(insertLock);
  if(!lock.isLocked())return;
  for(auto& slot:inserts)if(slot.instance&&!slot.bypass)total+=juce::jmax(0,slot.instance->getLatencySamples());
 }
 const int latency=(int)juce::jmin<int64_t>(total,maxInsertLatency);
 if(insertLatency.exchange(latency)!=latency||getLatencySamples()!=latency)setLatencySamples(latency);
}
