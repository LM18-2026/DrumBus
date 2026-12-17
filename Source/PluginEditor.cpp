#include "PluginEditor.h"
DrumBusEditor::DrumBusEditor(DrumBusProcessor& p):juce::AudioProcessorEditor(&p),processor(p){
 setLookAndFeel(&switchLook);
 
 for(auto* slider:{&matchOutput,&globalOutput}){
  addAndMakeVisible(*slider);
  slider->setSliderStyle(juce::Slider::LinearHorizontal);
  slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);
  slider->setNumDecimalPlacesToDisplay(1);
  slider->setTextValueSuffix(" dB");
 }
 addAndMakeVisible(globalBypass);
 matchOutputAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"matchOutput",matchOutput);
 globalOutputAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"globalOutput",globalOutput);
 globalBypassAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"globalBypass",globalBypass);
 addAndMakeVisible(moduleOrder);
 addAndMakeVisible(insertMode);
 insertModeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"insertMode",insertMode);
 for(int i=0;i<4;++i){
  addAndMakeVisible(insertSelect[i]);addAndMakeVisible(insertRemove[i]);addAndMakeVisible(insertBypass[i]);
  insertSelect[i].setButtonText("EMPTY");insertRemove[i].setButtonText("X");insertBypass[i].setButtonText("BYP");
  addAndMakeVisible(insertEdit[i]);addAndMakeVisible(insertUp[i]);
  insertEdit[i].setButtonText("EDIT");insertUp[i].setButtonText("UP");
  insertEdit[i].onClick=[this,i]{openInsertEditor(i);};
  insertUp[i].onClick=[this,i]{
   if(i==0)return;
   insertWindows[i].reset();insertWindows[i-1].reset();
   {juce::ScopedLock lock(processor.insertLock);std::swap(processor.inserts[i],processor.inserts[i-1]);}
   refreshInsertControls();
  };
  insertSelect[i].onClick=[this,i]{chooseInsert(i);};
  insertRemove[i].onClick=[this,i]{insertWindows[i].reset();processor.removeInsert(i);refreshInsertControls();};
  insertBypass[i].onClick=[this,i]{juce::ScopedLock lock(processor.insertLock);processor.inserts[i].bypass=insertBypass[i].getToggleState();};
 }

 moduleOrder.onClick=[this]{if(auto* p=processor.state.getParameter("moduleOrder")){p->beginChangeGesture();p->setValueNotifyingHost(p->getValue()>0.5f?0.f:1.f);p->endChangeGesture();}};
 addAndMakeVisible(loadRef);addAndMakeVisible(customName);
 addAndMakeVisible(fixedRefFolder);addAndMakeVisible(selectRefFolder);
 juce::PropertiesFile::Options refOptions;refOptions.applicationName="BALLPARK";refOptions.filenameSuffix="settings";refOptions.folderName="LM18";refOptions.osxLibrarySubFolder="Application Support";
 refPreferences.setStorageParameters(refOptions);
 auto* prefs=refPreferences.getUserSettings();
 fixedRefFolder.setToggleState(prefs->getBoolValue("fixedReferenceFolder",false),juce::dontSendNotification);
 selectRefFolder.setTooltip(prefs->getValue("referenceFolder","Select reference folder"));
 fixedRefFolder.onClick=[this]{auto* p=refPreferences.getUserSettings();p->setValue("fixedReferenceFolder",fixedRefFolder.getToggleState());p->saveIfNeeded();};
 selectRefFolder.onClick=[this]{
  auto* p=refPreferences.getUserSettings();auto initial=juce::File(p->getValue("referenceFolder",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getFullPathName()));
  folderChooser=std::make_unique<juce::FileChooser>("Select fixed reference folder",initial);
  juce::Component::SafePointer<DrumBusEditor> safe(this);
  folderChooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe](const juce::FileChooser& fc){if(safe==nullptr||!fc.getResult().isDirectory())return;auto* p=safe->refPreferences.getUserSettings();p->setValue("referenceFolder",fc.getResult().getFullPathName());p->setValue("fixedReferenceFolder",true);p->saveIfNeeded();safe->fixedRefFolder.setToggleState(true,juce::dontSendNotification);safe->selectRefFolder.setTooltip(fc.getResult().getFullPathName());});
 };
 customName.setJustificationType(juce::Justification::centred);customName.setFont(juce::Font(juce::FontOptions(11.f)));
 customName.setText(processor.getCustomReference().name,juce::dontSendNotification);
 loadRef.onClick=[this]{
  if(refWorker)return;
  auto* p=refPreferences.getUserSettings();juce::File initial;
  if(p->getBoolValue("fixedReferenceFolder",false)){auto folder=p->getValue("referenceFolder");if(juce::File::isAbsolutePath(folder)){juce::File candidate(folder);if(candidate.isDirectory())initial=candidate;}}
  refChooser=std::make_unique<juce::FileChooser>("Select reference audio",initial,"*.wav;*.aif;*.aiff;*.flac");
  juce::Component::SafePointer<DrumBusEditor> safe(this);
  refChooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser){if(safe!=nullptr&&chooser.getResult().existsAsFile())safe->startReference(chooser.getResult());});
 };
 addAndMakeVisible(referenceType);
 referenceType.addItem("KIT",1);referenceType.addItem("KICK",2);referenceType.addItem("SNARE",3);referenceType.addItem("HIHAT",4);referenceType.addItem("TOMS",5);referenceType.addItem("AG1",6);referenceType.addItem("PNO1",7);referenceType.addItem("CUSTOM",8);
 referenceAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,"referenceType",referenceType);
 addAndMakeVisible(sweetEnabled);
 sweetEnableAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"sweetEnable",sweetEnabled);
 auto addSweet=[&](juce::Slider& slider,const char* id,int digits){
  addAndMakeVisible(slider);
  slider.setSliderStyle(juce::Slider::LinearHorizontal);
  slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,70,23);
  slider.setNumDecimalPlacesToDisplay(digits);
 };
 addSweet(sweetBass,"sweetBass",1);addSweet(sweetTreble,"sweetTreble",1);
 addSweet(sweetFreq,"sweetFreq",0);addSweet(sweetGain,"sweetGain",1);
 addSweet(sweetQ,"sweetQ",2);addSweet(sweetSat,"sweetSat",1);
 sweetBassAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetBass",sweetBass);
 sweetTrebleAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetTreble",sweetTreble);
 sweetFreqAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetFreq",sweetFreq);
 sweetGainAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetGain",sweetGain);
 sweetQAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetQ",sweetQ);
 sweetSatAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"sweetSat",sweetSat);
 addAndMakeVisible(meterReset);
 meterReset.onClick=[this]{processor.resetMeters();};
 addAndMakeVisible(analyse);addAndMakeVisible(enabled);addAndMakeVisible(blend);addAndMakeVisible(depth);addAndMakeVisible(tiltAmount);addAndMakeVisible(reverbWet);addAndMakeVisible(reverbLength);addAndMakeVisible(reverbEnabled);addAndMakeVisible(compEnabled);addAndMakeVisible(compInput);addAndMakeVisible(compOutput);addAndMakeVisible(compAttack);addAndMakeVisible(compRelease);addAndMakeVisible(compRatio);addAndMakeVisible(compMode);
 compEnableAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"compEnable",compEnabled);
 compMode.addItem("STEREO",1);compMode.addItem("DUAL MONO",2);
 compModeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,"compMode",compMode);
 auto setup=[&](juce::Slider& slider,const juce::String& id){
  slider.setSliderStyle(juce::Slider::LinearHorizontal);
  slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,66,23);
  slider.setNumDecimalPlacesToDisplay(2);
 };
 for(auto* slider:{&compInput,&compOutput,&compAttack,&compRelease})setup(*slider,"");
 compInputAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"compInput",compInput);
 compOutputAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"compOutput",compOutput);
 compAttackAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"compAttack",compAttack);
 compReleaseAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"compRelease",compRelease);
 compRatio.addItem("4:1",1);compRatio.addItem("8:1",2);compRatio.addItem("12:1",3);compRatio.addItem("20:1",4);
 compRatioAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,"compRatio",compRatio);
 for(auto* knob:{&reverbWet,&reverbLength}){
  knob->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  knob->setTextBoxStyle(juce::Slider::TextBoxBelow,false,90,24);
  knob->setNumDecimalPlacesToDisplay(0);
 }
 blend.setSliderStyle(juce::Slider::LinearHorizontal);
 blend.setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);
 blend.setNumDecimalPlacesToDisplay(0);
 blendAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"blend",blend);
 depth.setSliderStyle(juce::Slider::LinearHorizontal);
 depth.setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);
 depth.setNumDecimalPlacesToDisplay(0);
 depthAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"strength",depth);
 tiltAmount.setSliderStyle(juce::Slider::LinearHorizontal);
 tiltAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,65,24);
 tiltAmount.setNumDecimalPlacesToDisplay(1);
 tiltAmountAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"tiltDb",tiltAmount);
 tiltEnabledAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"tiltEnable",tiltEnabled);
 addAndMakeVisible(ambienceIR);
 for(auto* sl:{&wetLoCut,&wetHiCut}){addAndMakeVisible(*sl);sl->setSliderStyle(juce::Slider::LinearHorizontal);sl->setTextBoxStyle(juce::Slider::TextBoxRight,false,62,24);sl->setNumDecimalPlacesToDisplay(0);sl->setTextValueSuffix(" Hz");}
 wetLoA=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"wetLoCut",wetLoCut);
 wetHiA=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"wetHiCut",wetHiCut);

 addAndMakeVisible(wetInvert);wetInvertA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"wetInvert",wetInvert);
 ambienceIR.addItem("LexRoom1",1);ambienceIR.addItem("Not Near",2);ambienceIR.addItem("5 m",3);ambienceIR.addItem("15 m",4);
 ambienceIRAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,"ambienceIR",ambienceIR);
 reverbWetAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"reverbMix",reverbWet);
 reverbLengthAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,"reverbLength",reverbLength);
 reverbEnableAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"reverbEnable",reverbEnabled);
 addAndMakeVisible(autoEqReset);autoEqReset.onClick=[this]{processor.resetAutoEq();responseCurve.fill(0.f);repaint();};
 analyse.onClick=[this]{
  if(auto* p=processor.state.getParameter("listen")){
   p->beginChangeGesture();p->setValueNotifyingHost(1.f);p->endChangeGesture();
  }
 };

 enableAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"enable",enabled);
 processor.getEqResponse(responseCurve);
 const auto initReset=[&](NumericSlider& slider,const char* id){if(auto* p=processor.state.getParameter(id))slider.resetValue=p->convertFrom0to1(p->getDefaultValue());slider.addMouseListener(&slider,true);};
 initReset(wetLoCut,"wetLoCut");initReset(wetHiCut,"wetHiCut");
 initReset(matchOutput,"matchOutput");initReset(globalOutput,"globalOutput");initReset(blend,"blend");initReset(depth,"strength");initReset(tiltAmount,"tiltDb");initReset(reverbWet,"reverbMix");initReset(reverbLength,"reverbLength");initReset(compInput,"compInput");initReset(compOutput,"compOutput");initReset(compAttack,"compAttack");initReset(compRelease,"compRelease");initReset(sweetBass,"sweetBass");initReset(sweetTreble,"sweetTreble");initReset(sweetFreq,"sweetFreq");initReset(sweetGain,"sweetGain");initReset(sweetQ,"sweetQ");initReset(sweetSat,"sweetSat");
 const char* ids[]={"Freq","Q","Sens","Range","Attack","Release"};
 const char* suffix[]={" Hz",""," dB"," dB"," ms"," ms"};
 const char* switches[]={"On","Listen","Delta"};
 addAndMakeVisible(dsDual);addAndMakeVisible(dsEnd);
 addAndMakeVisible(dsSection);dsSectionA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"deessSection",dsSection);
 const char* mudIds[]={"mudHP","mudLP","mudThreshold","mudRange","mudAttack","mudRelease"};
 const char* mudUnits[]={" Hz"," Hz"," dB"," dB"," ms"," ms"};
 for(int j=0;j<6;++j){auto& sl=mudSliders[j];addAndMakeVisible(sl);sl.setSliderStyle(juce::Slider::LinearHorizontal);sl.setTextBoxStyle(juce::Slider::TextBoxRight,false,72,24);sl.setTextValueSuffix(mudUnits[j]);mudSA[j]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,mudIds[j],sl);initReset(sl,mudIds[j]);}
 const char* mudBIds[]={"mudOn","mudEnd","mudDual","mudListen","mudDelta"};
 const char* mudLabels[]={"ON","POST AUTO EQ","DUAL MONO","LISTEN","DELTA"};
 for(int j=0;j<5;++j){addAndMakeVisible(mudButtons[j]);mudButtons[j].setButtonText(mudLabels[j]);mudBA[j]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,mudBIds[j],mudButtons[j]);}
 dsEndA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"deessEnd",dsEnd);
 dsDualA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"deessDual",dsDual);
 for(int b=0;b<2;++b){
  const auto prefix=juce::String("ds")+juce::String(b);
  for(int j=0;j<6;++j){auto& sl=dsSliders[b][j];addAndMakeVisible(sl);sl.setSliderStyle(juce::Slider::LinearHorizontal);sl.setTextBoxStyle(juce::Slider::TextBoxRight,false,80,24);sl.setNumDecimalPlacesToDisplay(j==0||j==5?0:j==1?2:1);sl.setTextValueSuffix(suffix[j]);auto id=prefix+ids[j];dsSA[b][j]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,id,sl);initReset(sl,id.toRawUTF8());}
  for(int j=0;j<3;++j){auto& bt=dsButtons[b][j];bt.setButtonText(juce::String(switches[j]).toUpperCase());addAndMakeVisible(bt);dsBA[b][j]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,prefix+switches[j],bt);}
 }
 addAndMakeVisible(powerEnabled);
 powerAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"powerEnable",powerEnabled);
 for(auto* k:{&sweetBass,&sweetTreble,&sweetFreq,&sweetGain,&sweetQ,&sweetSat,&compInput,&compOutput,&compAttack,&compRelease}){
 k->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);k->setTextBoxStyle(juce::Slider::TextBoxBelow,false,80,22);}
 for(auto* k:{&sweetBass,&sweetTreble,&sweetSat,&reverbWet,&reverbLength,&blend,&depth})k->setTextValueSuffix(" %");
 for(auto* k:{&sweetGain,&compInput,&compOutput,&tiltAmount})k->setTextValueSuffix(" dB");
 sweetFreq.setTextValueSuffix(" Hz");compAttack.setTextValueSuffix(" ms");compRelease.setTextValueSuffix(" ms");
 addAndMakeVisible(powerDelta);addAndMakeVisible(powerCut);addAndMakeVisible(rmsMatch);addAndMakeVisible(pluginReset);
 powerDeltaA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"powerDelta",powerDelta);
 powerCutA=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"powerCut",powerCut);
 rmsMatch.onClick=[this]{processor.startAutoGain();};
 pluginReset.onClick=[this]{juce::Component::SafePointer<DrumBusEditor> safe(this);juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon).withTitle("RESET PLUGIN").withMessage("Reset all parameters and analysis to factory defaults?").withButton("RESET").withButton("CANCEL").withAssociatedComponent(this),[safe](int result){if(result==1&&safe!=nullptr)safe->processor.resetPlugin();});};
 setResizable(true,true);setResizeLimits(1750,920,2800,1400);setSize(1900,920);
 startTimerHz(10);
}

void DrumBusEditor::startReference(const juce::File& file){
 if(refWorker)return;
 refWorker=std::make_unique<RefWorker>();refWorker->file=file;
 loadRef.setEnabled(false);loadRef.setButtonText("ANALYSING");customName.setText(file.getFileName(),juce::dontSendNotification);
 refWorker->startThread();
}
void DrumBusEditor::resized(){
 const int widths[]={280,300,240,220,180,220,280};
 const int total=1720;
 const bool e=processor.state.getRawParameterValue("deessEnd")->load()>0.5f,r=processor.state.getRawParameterValue("moduleOrder")->load()>0.5f;
 const bool m=processor.state.getRawParameterValue("mudEnd")->load()>0.5f;
 std::vector<int> order{0};if(!m)order.push_back(6);if(!e)order.push_back(1);order.push_back(r?3:2);order.push_back(r?2:3);order.push_back(4);order.push_back(5);if(m)order.push_back(6);if(e)order.push_back(1);
 int x=10;const int h=getHeight()-180;
 for(int id:order){int w=(getWidth()-60)*widths[id]/total;panels[id]={x,60,w,h};x+=w+8;}
 auto place=[&](juce::Component& c,int id,int x,int y,int w,int h){auto p=panels[id];c.setBounds(p.getX()+x,p.getY()+y,w,h);};
 auto head=[&](juce::Component& c,int id){place(c,id,panels[id].getWidth()-55,8,45,25);};
 head(dsSection,1);head(mudButtons[0],6);head(enabled,0);head(reverbEnabled,2);head(compEnabled,3);head(sweetEnabled,4);head(powerEnabled,5);
 int w=panels[0].getWidth();place(referenceType,0,12,65,w-24,28);place(analyse,0,12,105,w-104,28);place(autoEqReset,0,w-86,105,74,28);place(loadRef,0,12,140,88,26);place(customName,0,106,140,w-118,26);place(fixedRefFolder,0,12,675,w-104,26);place(selectRefFolder,0,w-86,675,74,26);
 juce::Slider* eq[]={&depth,&blend,&tiltAmount,&matchOutput};
 for(int j=0;j<4;++j)place(*eq[j],0,12,360+j*75,w-24,32);
 w=panels[6].getWidth();place(mudButtons[1],6,10,43,w-20,25);place(mudButtons[2],6,10,75,w-20,25);
 for(int j=0;j<6;++j)place(mudSliders[j],6,12,258+j*56,w-24,24);
 place(mudButtons[3],6,10,590,(w-28)/2,25);place(mudButtons[4],6,w/2+4,590,(w-28)/2,25);
 w=panels[1].getWidth();place(dsEnd,1,10,43,w-20,25);place(dsDual,1,10,75,w-20,25);
 for(int b=0;b<2;++b){int y=110+b*305;for(int j=0;j<6;++j)place(dsSliders[b][j],1,58,y+25+j*36,w-68,18);for(int j=0;j<3;++j)place(dsButtons[b][j],1,10+j*(w-20)/3,y+244,(w-26)/3,23);}
 auto knobs=[&](int id,std::initializer_list<juce::Slider*> list){int j=0;int n=(int)list.size();int top=id==3?102:82;int step=n==2?245:(id==3?125:132);for(auto* k:list){k->setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);place(*k,id,24,top+j*step,panels[id].getWidth()-48,n==2?166:88);++j;}};
 for(auto* k:{&reverbWet,&reverbLength})k->setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
 place(reverbWet,2,24,82,panels[2].getWidth()-48,120);place(reverbLength,2,24,252,panels[2].getWidth()-48,120);
 place(ambienceIR,2,10,410,panels[2].getWidth()-20,28);
 place(wetLoCut,2,12,478,panels[2].getWidth()-24,24);place(wetHiCut,2,12,558,panels[2].getWidth()-24,24);
 place(wetInvert,2,12,630,panels[2].getWidth()-24,26);knobs(3,{&compInput,&compOutput,&compAttack,&compRelease});knobs(4,{&sweetBass,&sweetTreble});knobs(5,{&sweetFreq,&sweetGain,&sweetQ,&sweetSat});
 w=panels[3].getWidth();place(compRatio,3,10,600,(w-28)/2,25);place(compMode,3,w/2+4,600,(w-28)/2,25);
 place(powerDelta,5,10,600,panels[5].getWidth()-20,25);place(powerCut,5,10,632,panels[5].getWidth()-20,25);
 pluginReset.setBounds(getWidth()-400,12,150,30);
 moduleOrder.setBounds(getWidth()-240,12,230,30);
 place(insertMode,3,10,40,panels[3].getWidth()-20,24);
 for(int i=0;i<4;++i){
  const int y=100+i*70;
  place(insertSelect[i],3,10,y,panels[3].getWidth()-20,28);
  const int cell=(panels[3].getWidth()-20)/4;
  place(insertBypass[i],3,10,y+30,cell-3,25);
  place(insertEdit[i],3,10+cell,y+30,cell-3,25);
  place(insertUp[i],3,10+2*cell,y+30,cell-3,25);
  place(insertRemove[i],3,10+3*cell,y+30,cell-3,25);
 }
 refreshInsertControls();

 globalOutput.setBounds(getWidth()-340,getHeight()-82,320,25);globalBypass.setBounds(getWidth()-340,getHeight()-40,100,26);rmsMatch.setBounds(getWidth()-232,getHeight()-40,100,26);meterReset.setBounds(getWidth()-124,getHeight()-40,104,26);
}
void DrumBusEditor::paint(juce::Graphics& g){
 auto bg=juce::Colour(0xff101721),panel=juce::Colour(0xff1a2532),cyan=juce::Colour(0xff3dbadf),muted=juce::Colour(0xffd4e4f6);
 g.fillAll(bg);
 auto label=[&](juce::String t,juce::Rectangle<int> r,float size=12.f){g.setColour(muted);g.setFont(juce::Font(juce::FontOptions(size)));g.drawFittedText(t,r,juce::Justification::centred,1);};
 label("LM18 - BALLPARK | V0.57.1", {10,8,420,38},23.f);
 const bool vstMode=processor.state.getRawParameterValue("insertMode")->load()>0.5f;
 const char* names[]={"AUTO EQ","DE-ESSER","AMBIENCE",vstMode?"VST INSERTS":"1176","SWEET ENERGY","POWER EQ","DE-MUDDER"};
 for(int i=0;i<7;++i){auto p=panels[i];g.setColour(panel);g.fillRoundedRectangle(p.toFloat(),5);g.setColour(cyan);g.drawRoundedRectangle(p.toFloat(),5,1);label(names[i],p.withHeight(40).withTrimmedRight(55),15);}
 auto at=[&](int id,int x,int y,int w,int h){return juce::Rectangle<int>(panels[id].getX()+x,panels[id].getY()+y,w,h);};
 auto fmt=[](double v){return juce::String(v,std::abs(v)<1&&v!=0?2:std::abs(v)<10&&v!=std::round(v)?1:0);};
 auto scale=[&](juce::Slider& sl,bool rotary){
 auto b=sl.getBounds();auto lo=sl.getMinimum(),hi=sl.getMaximum();
 g.setColour(muted);g.setFont(juce::Font(juce::FontOptions(10.f)));
 if(rotary){auto cx=b.getCentreX();auto cy=b.getY()+(b.getHeight()-22)*0.5f;float rad=juce::jmin((float)b.getWidth(),(float)b.getHeight()-22)*0.49f;
 for(int i=0;i<=20;++i){float a=juce::MathConstants<float>::pi*(-0.75f+1.5f*i/20.f);float sn=std::sin(a),cs=std::cos(a);g.drawLine(cx+sn*rad,cy-cs*rad,cx+sn*(rad+((i%5==0)?5:2)),cy-cs*(rad+((i%5==0)?5:2)),1);if(i%5==0){auto v=sl.proportionOfLengthToValue(i/20.0);g.drawText(fmt(v),(int)(cx+sn*(rad+13))-20,(int)(cy-cs*(rad+10))-6,40,12,juce::Justification::centred);}}
 }else{int x=b.getX()+8,w=b.getWidth()-sl.getTextBoxWidth()-24,y=b.getBottom();for(int i=0;i<=20;++i){int xx=x+w*i/20;g.drawVerticalLine(xx,(float)y,(float)y+(i%5==0?5:2));if(i%5==0)g.drawText(fmt(sl.proportionOfLengthToValue(i/20.0)),xx-19,y+5,38,12,juce::Justification::centred);}}
 };
 const char* eqNames[]={"DEPTH","BLEND","TILT","OUTPUT"};juce::Slider* eq[]={&depth,&blend,&tiltAmount,&matchOutput};
 for(int j=0;j<4;++j){label(eqNames[j],eq[j]->getBounds().translated(0,-23).withHeight(20));scale(*eq[j],false);}
 auto graph=at(0,12,185,panels[0].getWidth()-24,120).toFloat();g.setColour(bg);g.fillRect(graph);g.setColour(muted);g.drawHorizontalLine((int)graph.getCentreY(),graph.getX(),graph.getRight());
 // Match the processor response grid exactly: 20 Hz to 20 kHz, logarithmic.
 g.setFont(juce::Font(juce::FontOptions(10.f)));
 for(double hz:{20.0,50.0,100.0,200.0,500.0,1000.0,2000.0,5000.0,10000.0,20000.0}){
  const float x=graph.getX()+graph.getWidth()*(float)(std::log(hz/20.0)/std::log(1000.0));
  g.setColour(muted.withAlpha(0.22f));g.drawLine(x,graph.getY(),x,graph.getBottom(),1.f);
  if(hz<20000.0){
   const auto t=hz>=1000.0?juce::String((int)(hz/1000.0))+"k":juce::String((int)hz);
   const int left=juce::jlimit((int)graph.getX(),(int)graph.getRight()-28,(int)x-14);
   g.setColour(muted);g.drawText(t,left,(int)graph.getBottom()+2,28,14,juce::Justification::centred);
  }
 }
 juce::Path path;for(size_t i=0;i<responseCurve.size();++i){float x=graph.getX()+graph.getWidth()*i/(responseCurve.size()-1),y=graph.getCentreY()-juce::jlimit(-30.f,30.f,responseCurve[i])*graph.getHeight()/60.f;if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}g.setColour(cyan);g.strokePath(path,juce::PathStrokeType(2));
 label(processor.matched.load()?"AUTO EQ READY":"ANALYSIS "+juce::String(processor.analysisPercent.load())+" %",at(0,12,325,panels[0].getWidth()-24,20));
 auto mg=at(6,12,115,panels[6].getWidth()-24,115).toFloat();g.setColour(bg);g.fillRect(mg);
 double ml=mudSliders[1].getValue(),mh=juce::jmin(mudSliders[0].getValue(),ml*0.98);
 juce::Path mp;for(int i=0;i<=180;++i){double f=20*std::pow(250.0,i/180.0),db=-10*std::log10((1+std::pow(mh/f,8))*(1+std::pow(f/ml,8)));float x=mg.getX()+mg.getWidth()*i/180.f,y=mg.getY()+mg.getHeight()*(float)juce::jlimit(0.0,1.0,-db/60);if(i==0)mp.startNewSubPath(x,y);else mp.lineTo(x,y);}g.setColour(cyan);g.strokePath(mp,juce::PathStrokeType(2));
 const char* mn[]={"HIGH PASS 24 dB/OCT","LOW PASS 24 dB/OCT","THRESHOLD","RANGE","ATTACK","RELEASE"};
 for(int j=0;j<6;++j){label(mn[j],mudSliders[j].getBounds().translated(0,-15).withHeight(14),11);scale(mudSliders[j],false);}
 for(int c=0;c<2;++c){auto rr=at(6,12,645+c*35,panels[6].getWidth()-24,8);g.setColour(bg);g.fillRect(rr);g.setColour(cyan);g.fillRect(rr.withWidth((int)(rr.getWidth()*juce::jlimit(0.f,24.f,processor.mudGR[c].load())/24.f)));label(juce::String(c?"GR R ":"GR L ")+juce::String(processor.mudGR[c].load(),1)+" dB",rr.translated(0,-18).withHeight(16),11);}
 const char* dsNames[]={"Hz","Q","THR","RANGE","ATT","REL"};
 for(int b=0;b<2;++b){int y=110+b*305;label(b?"SIZZLE":"HARSHNESS",at(1,10,y,panels[1].getWidth()-20,20),14);for(int j=0;j<6;++j){label(dsNames[j],at(1,5,y+25+j*36,52,18),10);scale(dsSliders[b][j],false);}for(int c=0;c<2;++c){auto rr=at(1,25,y+273+c*10,panels[1].getWidth()-40,5);g.setColour(bg);g.fillRect(rr);g.setColour(cyan);g.fillRect(rr.withWidth((int)(rr.getWidth()*juce::jlimit(0.f,12.f,processor.deessGR[b][c].load())/12.f)));}}
 auto drawKnobs=[&](std::initializer_list<juce::Slider*> ks,std::initializer_list<const char*> ns){auto it=ns.begin();for(auto* k:ks){label(*it++,k->getBounds().translated(0,-32).withHeight(18));scale(*k,true);}};
 drawKnobs({&reverbWet,&reverbLength},{"DRY / WET","LENGTH"});
 label("WET LO CUT",wetLoCut.getBounds().translated(0,-22).withHeight(18),11);
 label("WET HI CUT",wetHiCut.getBounds().translated(0,-22).withHeight(18),11);
 for(auto* sl:{&wetLoCut,&wetHiCut}){auto b=sl->getBounds();int x=b.getX()+8,w=b.getWidth()-sl->getTextBoxWidth()-24,y=b.getBottom();g.setColour(muted);g.setFont(juce::Font(juce::FontOptions(10.f)));for(int i=0;i<=10;++i){int xx=x+w*i/10;g.drawVerticalLine(xx,(float)y,(float)y+(i%5==0?5:2));if(i%5==0){auto v=sl->proportionOfLengthToValue(i/10.0);auto t=v>=1000?juce::String(v/1000, v==1500||v==10750?2:0)+"k":juce::String((int)v);g.drawText(t,xx-20,y+5,40,12,juce::Justification::centred);}}}if(!vstMode)drawKnobs({&compInput,&compOutput,&compAttack,&compRelease},{"INPUT","OUTPUT","ATTACK","RELEASE"});drawKnobs({&sweetBass,&sweetTreble},{"BASS","TREBLE"});drawKnobs({&sweetFreq,&sweetGain,&sweetQ,&sweetSat},{"FREQ","GAIN","Q","SAT"});
 if(!vstMode){auto gr=at(3,12,640,panels[3].getWidth()-24,10);g.setColour(bg);g.fillRect(gr);g.setColour(cyan);g.fillRect(gr.withWidth((int)(gr.getWidth()*juce::jlimit(0.f,30.f,processor.compGrVuDb.load())/30.f)));label("GR "+juce::String(grNumericDisplayed,1)+" dB",gr.translated(0,12).withHeight(18));}
 else label("LATENCY "+juce::String(processor.getLatencySamples())+" samples",at(3,10,410,panels[3].getWidth()-20,24));
 int mw=(getWidth()-380)/2;for(int i=0;i<2;++i){int x=10+i*mw,y=getHeight()-78;float vu=i?processor.outputVuDb.load():processor.inputVuDb.load(),peak=i?processor.outputPeakDb.load():processor.inputPeakDb.load(),rms=i?processor.outputRmsDb.load():processor.inputRmsDb.load();label(i?"OUTPUT":"INPUT",{x,y-18,mw-20,15});g.setColour(panel);g.fillRect(x,y,mw-20,14);g.setColour(cyan);g.fillRect(x,y,(int)((mw-20)*juce::jlimit(0.f,1.f,(vu+60)/60)),14);label("RMS "+juce::String(rms,1)+" dBFS | PEAK "+juce::String(peak,1)+" dBFS",{x,y+20,mw-20,22});}
 label("GLOBAL OUTPUT",{getWidth()-340,getHeight()-99,320,15});scale(globalOutput,false);
}

void DrumBusEditor::refreshInsertControls(){
 const bool mode=processor.state.getRawParameterValue("insertMode")->load()>0.5f;
 for(auto* c:std::array<juce::Component*,6>{&compInput,&compOutput,&compAttack,&compRelease,&compRatio,&compMode})c->setVisible(!mode);
 std::array<juce::String,4> names;
 std::array<bool,4> loaded{},bypassed{};
 {
  juce::ScopedTryLock lock(processor.insertLock);
  if(!lock.isLocked())return;
  for(int i=0;i<4;++i){
   const auto& slot=processor.inserts[i];
   loaded[i]=slot.instance!=nullptr;bypassed[i]=slot.bypass;
   names[i]=loaded[i]?slot.description.name:"EMPTY";
  }
 }
 for(int i=0;i<4;++i){
  insertEdit[i].setVisible(mode);insertUp[i].setVisible(mode);insertUp[i].setEnabled(i>0);insertEdit[i].setEnabled(loaded[i]);
  insertSelect[i].setVisible(mode);insertRemove[i].setVisible(mode);insertBypass[i].setVisible(mode);
  if(insertSelect[i].getButtonText()!=names[i])insertSelect[i].setButtonText(names[i]);
  insertBypass[i].setToggleState(bypassed[i],juce::dontSendNotification);
 }
}
namespace {
class InsertPicker : public juce::Component, private juce::ListBoxModel {
public:
 InsertPicker(juce::Array<juce::PluginDescription> files,std::function<void(juce::PluginDescription)> callback,std::function<void()> rescanCallback):all(std::move(files)),selected(std::move(callback)){
  addAndMakeVisible(search);addAndMakeVisible(list);addAndMakeVisible(load);addAndMakeVisible(rescan);
  rescan.setButtonText("RESCAN");rescan.onClick=[this,rescanCallback]{if(auto* w=findParentComponentOfClass<juce::DialogWindow>())w->exitModalState(0);juce::MessageManager::callAsync(rescanCallback);};
  search.setTextToShowWhenEmpty("Search VST3 effects...",juce::Colours::grey);
  search.onTextChange=[this]{filter();};
  search.onReturnKey=[this]{choose(list.getSelectedRow());};
  list.setModel(this);list.setRowHeight(26);
  load.setButtonText("LOAD");load.onClick=[this]{choose(list.getSelectedRow());};
  filter();setSize(540,480);
 }
 ~InsertPicker() override {list.setModel(nullptr);}
 void resized() override {auto b=getLocalBounds().reduced(10);search.setBounds(b.removeFromTop(30));b.removeFromTop(8);auto bottom=b.removeFromBottom(30);rescan.setBounds(bottom.removeFromRight(110));bottom.removeFromRight(8);load.setBounds(bottom);b.removeFromBottom(8);list.setBounds(b);}
private:
 juce::Array<juce::PluginDescription> all,visible;
 std::function<void(juce::PluginDescription)> selected;
 juce::TextEditor search;
 juce::ListBox list;
 juce::TextButton load,rescan;
 void filter(){
  visible.clear();auto q=search.getText().trim();
  for(auto& f:all)if((f.name+" "+f.manufacturerName).containsIgnoreCase(q)||q.isEmpty())visible.add(f);
  list.updateContent();list.deselectAllRows();if(!visible.isEmpty())list.selectRow(0);list.repaint();
 }
 int getNumRows() override{return visible.size();}
 void paintListBoxItem(int row,juce::Graphics& g,int w,int h,bool active) override{
  if(active)g.fillAll(juce::Colour(0xff24566c));
  g.setColour(juce::Colours::white);
  if(juce::isPositiveAndBelow(row,visible.size()))g.drawFittedText(visible[row].name+" / "+visible[row].manufacturerName,8,0,w-16,h,juce::Justification::centredLeft,1);
 }
 void listBoxItemDoubleClicked(int row,const juce::MouseEvent&) override{choose(row);}
 void returnKeyPressed(int row) override{choose(row);}
 void choose(int row){
  if(!juce::isPositiveAndBelow(row,visible.size()))return;
  auto file=visible[row];auto cb=selected;
  if(auto* window=findParentComponentOfClass<juce::DialogWindow>())window->exitModalState(0);
  juce::MessageManager::callAsync([cb,file]{cb(file);});
 }
};
void collectVst3Files(const juce::File& folder,juce::Array<juce::File>& files,int depth=0){
 if(depth>20||!folder.isDirectory())return;
 for(auto& f:folder.findChildFiles(juce::File::findFilesAndDirectories,false)){
  if(f.hasFileExtension("vst3")){
   if(!f.getFullPathName().containsIgnoreCase("BALLPARK")&&!f.getFullPathName().containsIgnoreCase("DrumBus")&&!files.contains(f))files.add(f);
  }else if(f.isDirectory()&&!f.isSymbolicLink())collectVst3Files(f,files,depth+1);
 }
}
}
void DrumBusEditor::chooseInsert(int index){
 auto* format=processor.insertFormats.getFormat(0);
 if(!format)return;
 auto cache=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("LM18/BALLPARK/VST3-cache.xml");
 juce::Component::SafePointer<DrumBusEditor> safe(this);
 auto show=[safe,index,cache](juce::Array<juce::PluginDescription> found){
  if(safe==nullptr)return;
  struct Sorter {int compareElements(const juce::PluginDescription& a,const juce::PluginDescription& b)const{return a.name.compareIgnoreCase(b.name);}} sorter;
  found.sort(sorter);
  auto callback=[safe,index](juce::PluginDescription desc){
   if(safe==nullptr)return;
   juce::String error;safe->insertWindows[index].reset();
   if(!safe->processor.loadInsert(index,desc,error))juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"VST3",error);
   safe->refreshInsertControls();
  };
  juce::DialogWindow::LaunchOptions options;
  options.content.setOwned(new InsertPicker(std::move(found),callback,[safe,index,cache]{if(safe!=nullptr){cache.deleteFile();safe->chooseInsert(index);}}));
  options.dialogTitle="Select VST3 effect";options.dialogBackgroundColour=juce::Colour(0xff1a2532);
  options.componentToCentreAround=safe.getComponent();options.escapeKeyTriggersCloseButton=true;options.useNativeTitleBar=true;options.resizable=true;
  options.launchAsync();
 };
 if(auto xml=juce::XmlDocument::parse(cache)){
  juce::Array<juce::PluginDescription> found;
  for(auto* e:xml->getChildIterator()){juce::PluginDescription d;if(d.loadFromXml(*e)&&!d.isInstrument)found.add(d);}
  if(!found.isEmpty()){show(found);return;}
 }
 auto scanner=juce::File::getSpecialLocation(juce::File::currentApplicationFile).getSiblingFile("BallparkScanner.exe");
 if(!scanner.existsAsFile()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"VST3","Scanner executable missing: "+scanner.getFullPathName());return;}
 auto paths=format->getDefaultLocationsToSearch();
 juce::Thread::launch([paths,scanner,cache,show]{
  juce::Array<juce::File> files;
  for(int i=0;i<paths.getNumPaths();++i)collectVst3Files(paths[i],files);
  juce::Array<juce::PluginDescription> found;
  juce::XmlElement database("VST3_CACHE");
  cache.getParentDirectory().createDirectory();
  auto log=cache.getSiblingFile("VST3-scan.log");
  log.replaceWithText("BALLPARK scan\n");
  for(auto& file:files){
   log.appendText("START "+file.getFullPathName()+"\n");
   auto temp=juce::File::createTempFile(".xml");
   juce::ChildProcess child;
   juce::StringArray args{scanner.getFullPathName(),file.getFullPathName(),temp.getFullPathName()};
   if(child.start(args,0)){
    if(!child.waitForProcessToFinish(20000)){child.kill();log.appendText("TIMEOUT\n");}
    else if(child.getExitCode()==0){
     if(auto xml=juce::XmlDocument::parse(temp)){
      for(auto* e:xml->getChildIterator()){juce::PluginDescription d;if(d.loadFromXml(*e)&&!d.isInstrument){found.add(d);database.addChildElement(d.createXml().release());}}
     }
    }
   }
   log.appendText("END exit="+juce::String((int)child.getExitCode())+"\n");
   temp.deleteFile();
  }
  cache.getParentDirectory().createDirectory();database.writeTo(cache);
  juce::MessageManager::callAsync([show,found]{show(found);});
 });
}

void DrumBusEditor::openInsertEditor(int index){
 if(insertWindows[index]){insertWindows[index]->setVisible(true);insertWindows[index]->toFront(true);return;}
 juce::AudioPluginInstance* instance=nullptr;
 {juce::ScopedLock lock(processor.insertLock);instance=processor.inserts[index].instance.get();}
 if(!instance)return;
 auto* editor=instance->createEditorIfNeeded();
 if(!editor)return;
 insertWindows[index]=std::make_unique<InsertWindow>(instance->getName(),editor);
}
