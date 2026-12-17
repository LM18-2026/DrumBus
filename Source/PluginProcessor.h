#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
class DrumBusProcessor : public juce::AudioProcessor, private juce::Timer {
public:
 DrumBusProcessor();
 ~DrumBusProcessor() override {stopTimer();}
 void prepareToPlay(double,int) override;
 void releaseResources() override {}
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
 bool isBusesLayoutSupported(const BusesLayout& b) const override {
  return b.getMainInputChannelSet()==juce::AudioChannelSet::stereo() && b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
 }
 juce::AudioProcessorEditor* createEditor() override;
 bool hasEditor() const override {return true;}
 const juce::String getName() const override {return "LM18 - BALLPARK";}
 bool acceptsMidi() const override {return false;}
 bool producesMidi() const override {return false;}
 bool isMidiEffect() const override {return false;}
 double getTailLengthSeconds() const override {return 0.1;}
 int getNumPrograms() override {return 1;}
 int getCurrentProgram() override {return 0;}
 void setCurrentProgram(int) override {}
 const juce::String getProgramName(int) override {return {};}
 void changeProgramName(int,const juce::String&) override {}
 void getStateInformation(juce::MemoryBlock&) override;
 void setStateInformation(const void*,int) override;
 juce::AudioProcessorValueTreeState state;
 // Subhost infrastructure: ownership stays on the control thread.
 struct InsertSlot {
  std::unique_ptr<juce::AudioPluginInstance> instance;
  juce::PluginDescription description;
  bool bypass=false;
 };
 std::array<InsertSlot,4> inserts;
 juce::CriticalSection insertLock;
 juce::AudioPluginFormatManager insertFormats;
 juce::MidiBuffer insertMidi;
 int insertBlockSize=0;
 void processInserts(juce::AudioBuffer<float>& buffer);
 juce::Array<juce::PluginDescription> scanInserts();
 bool loadInsert(int index,const juce::PluginDescription& description,juce::String& error);
 void removeInsert(int index);
 juce::CriticalSection insertRestoreLock;
 std::unique_ptr<juce::XmlElement> pendingInsertRestore;
 void restoreInserts();
 static constexpr int maxInsertLatency=1048576;
 std::atomic<int> insertLatency{0};
 juce::AudioBuffer<float> insertDryDelay;
 int insertDryWrite=0;
 void updateInsertLatency();




 std::array<std::array<std::atomic<float>,2>,2> deessGR{};
 std::array<std::atomic<float>,2> mudGR{};
 std::atomic<int> analysisPercent{0};
 std::atomic<bool> matched{false};
 std::atomic<float> compReductionDb{0.f},compGrVuDb{0.f};
 std::atomic<float> inputPeakDb{-100.f},outputPeakDb{-100.f},inputRmsDb{-100.f},outputRmsDb{-100.f};
 std::atomic<float> inputVuDb{-100.f},outputVuDb{-100.f};
 void resetPlugin();
 void resetAutoEq();
 struct CustomReference {std::array<double,30> power{};juce::String name;bool valid=false;};
 static CustomReference analyseCustomFile(const juce::File&);
 void setCustomReference(const CustomReference&);
 CustomReference getCustomReference();
 private: CustomReference customReference;
 public:
 std::atomic<bool> autoEqResetRequested{false};
 void startAutoGain() noexcept {autoGainStatus.store(1);autoGainRequest.store(true);}
 std::atomic<int> autoGainStatus{0};
 std::atomic<bool> autoGainRequest{false};
 std::atomic<float> autoGainCorrection{0.f};
 double autoIn=0,autoOut=0;
 int autoRemaining=0,autoSettle=0;
 std::atomic<bool> resetRequested{false};
 void resetMeters() noexcept {metersResetGeneration.fetch_add(1,std::memory_order_release);}
 static constexpr int eqDisplayPoints=160;
 using EqResponse=std::array<float,eqDisplayPoints>;
 bool getEqResponse(EqResponse& response);
private:
 static constexpr int bands=30,fftOrder=12,fftSize=1<<fftOrder;
 static juce::AudioProcessorValueTreeState::ParameterLayout params();
 void timerCallback() override;
 void analyseReference();
 void loadScaledReverb(float lengthControl,int ir);
 int lastAmbienceIR=0;
 std::atomic<int> activeAmbienceIR{0};
 void buildMatch();
 void restoreSavedMatch();
 void analyseFrame(const float* samples,std::array<double,bands>& totals);
 int bandForFrequency(double hz) const;
 juce::dsp::FFT fft{fftOrder};
 std::array<double,bands> reference{},input{},frequencies{};
 std::array<float,bands> savedMatchGains{};
 bool savedMatchValid=false;
 std::array<double,bands> savedInputSpectrum{};
 bool savedInputValid=false;
 std::atomic<float> savedRmsTrim{1.f};
 std::atomic<bool> restoreRmsRequested{false};
 std::array<float,fftSize> window{},frame{};
 std::array<float,fftSize*2> fftData{};
 using EqBank=std::array<std::array<juce::dsp::IIR::Filter<float>,bands>,2>;
 std::array<EqBank,2> eqBanks;
 std::atomic<int> activeEqBank{0},pendingEqBank{-1};
 std::atomic<bool> eqCrossfading{false};
 int eqFadeRemaining=0,eqFadeTotal=1,eqFadeFrom=0,eqFadeTo=0;
 bool eqFadeFromDry=false;
 juce::AudioBuffer<float> captured,processed,reverbBuffer;
 juce::dsp::Convolution reverb;
 juce::SmoothedValue<float> reverbMix,matchOutputSmooth,globalOutputSmooth,bypassSmooth;
 juce::AudioBuffer<float> bypassDry;
 float lastReverbLength=0.f;
 float eqLevelGain=1.f;
 // Measured RedEQ bass/treble curves: 14 minimum-phase peaking sections each.
 static constexpr int sweetBands=14;
 struct SweetBiquad {
  double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
  void setPeak(double sr,double hz,double q,double db) noexcept {
   const double w=juce::MathConstants<double>::twoPi*juce::jlimit(10.0,sr*0.46,hz)/sr;
   const double alpha=std::sin(w)/(2.0*q),cs=std::cos(w),A=std::pow(10.0,db/40.0);
   const double inv=1.0/(1.0+alpha/A);
   b0=(1.0+alpha*A)*inv;b1=-2.0*cs*inv;b2=(1.0-alpha*A)*inv;
   a1=-2.0*cs*inv;a2=(1.0-alpha/A)*inv;
  }
  float process(float x) noexcept {
   const double y=b0*x+z1;
   z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
   return (float)y;
  }
  void reset() noexcept {z1=z2=0.0;}
 };
 struct DeessState { double low=0,band=0,power=0,rest=0,gain=0; };
 std::array<std::array<DeessState,2>,2> deess{};
 void processDeess(juce::AudioBuffer<float>&,int);
 struct MudStage {double low=0,band=0; double run(double x,double g,double k,bool hp){double v=(band+g*(x-low))/(1+g*(g+k)),l=low+g*v;band=2*v-band;low=2*l-low;return hp?x-k*v-l:l;}};
 std::array<MudStage,2> wetHP{},wetLP{};
 juce::SmoothedValue<float> wetHPHz,wetLPHz,wetHPMix,wetLPMix,wetPolarity;
 struct MudChannel {std::array<MudStage,4> filter{};double power=0,rest=0,gain=0;};
 std::array<MudChannel,2> mud{};
 double mudMix=0;
 void processMud(juce::AudioBuffer<float>&,int);
 std::array<std::array<SweetBiquad,sweetBands>,2> sweetBass{},sweetTreble{};
 std::array<SweetBiquad,2> sweetParam{};
 std::array<float,2> powerLow{};
 juce::SmoothedValue<float> powerCutMix,powerDeltaMix;
 juce::SmoothedValue<float> sweetBassSmooth,sweetTrebleSmooth,sweetGainSmooth,sweetSatSmooth;
 float sweetLastFreq=1000.f,sweetLastQ=1.f;

 std::array<float,2> tiltLowState{{0.f,0.f}};
 float tiltLowCoeff=0.f;
 juce::SmoothedValue<float> tiltGainSmooth;
 double rmsInputSum=0.0,rmsOutputSum=0.0;
 int rmsSamples=0;
 float rmsTrim=1.f;
 juce::SmoothedValue<float,juce::ValueSmoothingTypes::Multiplicative> rmsTrimSmooth;
 std::atomic<unsigned> metersResetGeneration{0};
 unsigned metersAppliedGeneration=0;
 double meterInputPower=0.0,meterOutputPower=0.0;
 double meterInputEnergy=0.0,meterOutputEnergy=0.0;
 juce::uint64 meterFrames=0;
 float meterInputMax=0.f,meterOutputMax=0.f;
 std::array<float,2> compEnvelope{{0.f,0.f}},compGainDb{{0.f,0.f}};
 float compStereoEnvelope=0.f,compStereoGainDb=0.f,compGrVuState=0.f;
 juce::SmoothedValue<float> compModeSmooth;
 juce::SmoothedValue<float> compEnableSmooth;
 std::atomic<int> capturedCount{0};
 int captureSize=0;
 std::atomic<bool> readyToMatch{false};
 float eqOutputGain=1.f;
 float lastStrength=35.f;
 bool wasListening=false;
 juce::SpinLock eqLock;
 double rate=48000.0;
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumBusProcessor)
};
