#include <JuceHeader.h>
#include "DrumEngine.h"
#include "BinaryData.h"
#include <atomic>
#include <memory>

using namespace juce;
using namespace ciapo;
static const std::vector<uint8_t>& embeddedBank(){
 static const std::vector<uint8_t> bytes=[](){
  std::vector<uint8_t> result;
  for(int i=0;i<100;++i){
   const auto name=String::formatted("drumbank_%02d_bin",i);int size=0;
   const char* data=BinaryData::getNamedResource(name.toRawUTF8(),size);
   if(data==nullptr||size<=0)break;
   auto p=reinterpret_cast<const uint8_t*>(data);
   result.insert(result.end(),p,p+size);
  }
  return result;
 }();
 return bytes;
}
static String maskID(int k,int l){return "pattern"+String(k)+"_"+String(l);}
static String levelID(int l){return "level"+String(l);}
static AudioProcessorValueTreeState::ParameterLayout layout(){
 AudioProcessorValueTreeState::ParameterLayout x;
 x.add(std::make_unique<AudioParameterChoice>(ParameterID("kit",1),"Style",StringArray{"Bedroom","Pop"},0));
 x.add(std::make_unique<AudioParameterBool>(ParameterID("auto",1),"Host groove",false));
 auto knob=[&](const char* id,const char* name,float value){x.add(std::make_unique<AudioParameterFloat>(ParameterID(id,1),name,NormalisableRange<float>(0,1,.001f),value));};
 knob("master","Master",.84f);knob("room","Room",.0f);knob("human","Humanize",.33f);knob("swing","Swing",.10f);
 x.add(std::make_unique<AudioParameterInt>(ParameterID("tempo",1),"Preview BPM",40,220,80));
 for(int l=0;l<lanes;l++){
  x.add(std::make_unique<AudioParameterFloat>(ParameterID(levelID(l),1),String(names[l])+ " level",NormalisableRange<float>(0,1,.001f),.92f));
  for(int k=0;k<kits;k++)x.add(std::make_unique<AudioParameterInt>(ParameterID(maskID(k,l),1),String(k?"Pop ":"Bedroom ")+names[l]+" steps",0,65535,patterns[k][l]));
 }
 return x;
}
class Drums final:public AudioProcessor {
public:
 AudioProcessorValueTreeState state{*this,nullptr,"CIAPO_DRUMS",layout()};
 std::atomic<int> activeStep{-1};
 std::atomic<bool> samplesReady{false};
 std::array<std::atomic<int>,lanes> padFlash{};
 std::atomic<uint32_t> audition{0};
 std::atomic<bool> preview{false};
 Drums():AudioProcessor(BusesProperties().withOutput("Stereo",AudioChannelSet::stereo(),true)) {
  for(int l=0;l<lanes;l++)padFlash[l].store(0);
  kit=state.getRawParameterValue("kit");automatic=state.getRawParameterValue("auto");
  paramTempo=state.getRawParameterValue("tempo");master=state.getRawParameterValue("master");room=state.getRawParameterValue("room");human=state.getRawParameterValue("human");swing=state.getRawParameterValue("swing");
  for(int l=0;l<lanes;l++){levels[l]=state.getRawParameterValue(levelID(l));for(int k=0;k<kits;k++)masks[k][l]=state.getRawParameterValue(maskID(k,l));}
 }
 const String getName()const override{return "Ciapo Drums";}
 bool acceptsMidi()const override{return true;} bool producesMidi()const override{return false;}
 bool isMidiEffect()const override{return false;} double getTailLengthSeconds()const override{return 6;}
 int getNumPrograms()override{return 1;} int getCurrentProgram()override{return 0;}
 void setCurrentProgram(int)override{} const String getProgramName(int)override{return {};}void changeProgramName(int,const String&)override{}
 bool isBusesLayoutSupported(const BusesLayout& l)const override {return l.getMainInputChannelSet().isDisabled() && (l.getMainOutputChannelSet()==AudioChannelSet::stereo()||l.getMainOutputChannelSet()==AudioChannelSet::mono());}
 void prepareToPlay(double sr,int)override{rate=sr;const auto& bank=embeddedBank();samplesReady.store(engine.prepare(sr,bank.data(),bank.size()));previewPPQ=0;wasPreview=false;activeStep=-1;}
 void releaseResources()override{engine.reset();samplesReady.store(false);}
 void getStateInformation(MemoryBlock& dest)override{auto xml=state.copyState().createXml();copyXmlToBinary(*xml,dest);}
 void setStateInformation(const void* data,int n)override{if(auto xml=getXmlFromBinary(data,n))if(xml->hasTagName(state.state.getType()))state.replaceState(ValueTree::fromXml(*xml));}
 bool hasEditor()const override{return true;} AudioProcessorEditor* createEditor()override;
 void change(const String& id,float value){if(auto* p=state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();}}
 int selectedKit()const{return jlimit(0,1,int(kit->load()));}
 int mask(int k,int l)const{return int(masks[k][l]->load());}
 float level(int l)const{return levels[l]->load();}
 float param(const String& p){return state.getRawParameterValue(p)->load();}
 void processBlock(AudioBuffer<float>& buffer,MidiBuffer& midi)override{
  ScopedNoDenormals no;
  buffer.clear();const int n=buffer.getNumSamples();if(n==0||buffer.getNumChannels()==0)return;
  int k=selectedKit();float h=human->load(),sw=swing->load(),m=master->load(),r=room->load();
  std::array<float,lanes> lev;std::array<int,lanes> pat;for(int l=0;l<lanes;l++){lev[l]=level(l);pat[l]=mask(k,l);}
  bool playing=false;double bpm=paramTempo->load(),ppq=0;bool gotPPQ=false;
  if(auto* ph=getPlayHead())if(auto pos=ph->getPosition()){
   playing=pos->getIsPlaying();if(playing)if(auto b=pos->getBpm())bpm=jlimit(20.,400.,*b);
   if(auto q=pos->getPpqPosition()){ppq=*q;gotPPQ=true;}
  }
  bool pv=preview.load()&&!playing;
  if(pv&&!wasPreview)previewPPQ=0;wasPreview=pv;
  bool run=(playing&&gotPPQ&&automatic->load()>.5f)||pv;
  double start=pv?previewPPQ:ppq, qPerSample=bpm/(60*rate);
  Hit hits[256];int num=run?collectHits(start,start+n*qPerSample,qPerSample,n,sw,h,hits,256):0,idx=0;
  if(pv)previewPPQ+=n*qPerSample;
  if(!run)activeStep.store(-1);
  auto hit=[&](int l,float vel){if(l>=0&&l<lanes){engine.trigger(k,l,vel);padFlash[l].fetch_add(1);}};
  uint32_t pads=audition.exchange(0);for(int l=0;l<lanes;l++)if(pads&(1u<<l))hit(l,.9f);
  auto it=midi.begin(),end=midi.end();
  auto* a=buffer.getWritePointer(0);auto* b=buffer.getNumChannels()>1?buffer.getWritePointer(1):nullptr;
  for(int i=0;i<n;++i){
   while(it!=end&&(*it).samplePosition<=i){auto msg=(*it).getMessage();if(msg.isNoteOn())hit(laneForNote(msg.getNoteNumber()),msg.getFloatVelocity());++it;}
   while(idx<num&&hits[idx].offset<=i){
    auto s=hits[idx++].step;int step=stepIndex(s);activeStep.store(step);
    for(int l=0;l<lanes;l++)if(pat[l]&(1<<step)){
     float v;
     if(k==0){const float vb[lanes]={.67f,.63f,.56f,.44f,.42f,.55f,.52f,.55f};v=vb[l];if(l==3||l==4)v=step%4==0?.49f:.32f;}
     else {const float vp[lanes]={.86f,.91f,.65f,.67f,.56f,.79f,.76f,.79f};v=vp[l];if(l==3||l==4)v=step%4==0?.70f:.52f;}
     v+=h*.22f*(random01(uint32_t(s*31+l*997))-0.5f);hit(l,jlimit(.12f,1.f,v));
    }
   }
   float x,y;engine.tick(x,y,lev,m,r);a[i]=b?x:0.5f*(x+y);if(b)b[i]=y;
  }
  midi.clear();
 }
private:
 Engine engine;double rate=44100,previewPPQ=0;bool wasPreview=false;
 std::atomic<float>* kit=nullptr,*automatic=nullptr,*master=nullptr,*room=nullptr,*human=nullptr,*swing=nullptr,*paramTempo=nullptr;
 std::atomic<float>* levels[lanes]{};std::atomic<float>* masks[kits][lanes]{};
};

class StudioLook final:public LookAndFeel_V4{
public:
 StudioLook(){
  setColour(TextButton::buttonColourId,Colour(0xff303030));setColour(TextButton::buttonOnColourId,Colour(0xffbd9a79));
  setColour(TextButton::textColourOffId,Colour(0xffe6e1d9));setColour(TextButton::textColourOnId,Colour(0xff201c19));
  setColour(Slider::thumbColourId,Colour(0xffc7a582));setColour(Slider::rotarySliderFillColourId,Colour(0xffc7a582));
  setColour(Slider::rotarySliderOutlineColourId,Colour(0xff45413d));setColour(Slider::trackColourId,Colour(0xffc7a582));
  setColour(Slider::backgroundColourId,Colour(0xff43403b));setColour(Slider::textBoxTextColourId,Colours::whitesmoke);
  setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);setColour(Slider::textBoxBackgroundColourId,Colour(0xff20201f));
 }
 void drawButtonBackground(Graphics& g,Button& b,const Colour& bg,bool hover,bool down)override{
  auto c=bg; if(hover)c=c.brighter(.10f);if(down)c=c.darker(.16f);
  g.setColour(c);g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(.6f),5.f);
 }
};
class DrumsEditor final:public AudioProcessorEditor,private Timer{
 Drums& p;StudioLook look;
 TextButton bedroom{"Bedroom"},pop{"Pop"},automatic{"DAW Sync"},preview{"Preview"},reset{"Reset"},clear{"Clear"};
 std::array<TextButton,lanes> pads;
 std::array<std::array<TextButton,steps>,lanes> grid;
 std::array<Slider,lanes> mixer;
 std::array<Slider,5> knobs;
 std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,lanes> levels;
 std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,5> attaches;
 std::array<int,lanes> lastFlash{}, glow{};
 const char* knobIDs[5]={"tempo","master","room","human","swing"};
 const char* knobLabels[5]={"BPM","VOLUME","ROOM","HUMAN","SWING"};
 
 Colour accent()const{return p.selectedKit()==0?Colour(0xffbfa185):Colour(0xff9aafac);}
 static Colour base(){return Colour(0xff181919);}
public:
 DrumsEditor(Drums& proc):AudioProcessorEditor(proc),p(proc){
  setLookAndFeel(&look);setSize(900,562);setResizable(false,false);
  for(auto* b:{&bedroom,&pop,&automatic,&preview,&reset,&clear})addAndMakeVisible(b);
  bedroom.onClick=[this]{p.change("kit",0);p.change("tempo",80);refresh();};pop.onClick=[this]{p.change("kit",1);p.change("tempo",112);refresh();};
  automatic.onClick=[this]{p.change("auto",p.param("auto")>.5f?0:1);refresh();};
  preview.onClick=[this]{p.preview.store(!p.preview.load());refresh();};
  reset.onClick=[this]{int k=p.selectedKit();for(int l=0;l<lanes;l++)p.change(maskID(k,l),float(patterns[k][l]));refresh();};
  clear.onClick=[this]{int k=p.selectedKit();for(int l=0;l<lanes;l++)p.change(maskID(k,l),0);refresh();};
  for(int l=0;l<lanes;l++){
   auto& pad=pads[l];pad.setButtonText(names[l]);pad.setTooltip(String(names[l])+" / MIDI "+String(notes[l]));addAndMakeVisible(pad);pad.onClick=[this,l]{p.audition.fetch_or(1u<<l);};
   mixer[l].setSliderStyle(Slider::LinearHorizontal);mixer[l].setTextBoxStyle(Slider::NoTextBox,false,0,0);
   mixer[l].setTooltip(String(names[l])+" level");addAndMakeVisible(mixer[l]);levels[l]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state,levelID(l),mixer[l]);
   for(int s=0;s<steps;s++){auto& b=grid[l][s];b.setTooltip(String(names[l])+" / step "+String(s+1));addAndMakeVisible(b);
    b.onClick=[this,l,s]{int k=p.selectedKit();p.change(maskID(k,l),float(p.mask(k,l)^(1<<s)));refresh();};
   }
  }
  for(int i=0;i<5;i++){auto& sl=knobs[i];sl.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);sl.setTextBoxStyle(Slider::TextBoxBelow,false,50,16);sl.setNumDecimalPlacesToDisplay(i==0?0:2);sl.setTooltip(knobLabels[i]);addAndMakeVisible(sl);attaches[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state,knobIDs[i],sl);}
  refresh();startTimerHz(30);
 }
 ~DrumsEditor()override{stopTimer();setLookAndFeel(nullptr);}
 void resized()override{
  bedroom.setBounds(27,78,122,34);pop.setBounds(153,78,110,34);
  automatic.setBounds(569,78,100,34);preview.setBounds(675,78,92,34);reset.setBounds(773,78,50,34);clear.setBounds(829,78,44,34);
  for(int l=0;l<lanes;l++){int y=156+l*38;pads[l].setBounds(28,y,104,28);mixer[l].setBounds(141,y,83,28);
   for(int s=0;s<steps;s++)grid[l][s].setBounds(235+s*39+(s/4)*4,y,32,28);
  }
  for(int i=0;i<5;i++)knobs[i].setBounds(418+i*90,473,76,77);
 }
 void paint(Graphics& g)override{
  g.fillAll(base());g.setColour(Colour(0xffe4dfd6));g.setFont(Font(27.f,Font::bold));g.drawText(String::fromUTF8("ciapò"),28,18,98,36,Justification::centredLeft);
  g.setFont(Font(27.f,Font::plain));g.drawText("DRUMS",127,18,160,36,Justification::centredLeft);
  g.setColour(Colour(0xff96938d));g.setFont(12.f);g.drawText("ACOUSTIC DRUMS",575,22,295,23,Justification::centredRight);
  g.setColour(Colour(0xff343636));g.drawHorizontalLine(64,27,873);g.drawHorizontalLine(459,27,873);
  g.setColour(Colour(0xff252727));g.fillRoundedRectangle(20,122,860,328,9);
  g.setFont(11.f);g.setColour(Colour(0xffb4b1a9));g.drawText("INSTRUMENT",28,129,105,19,Justification::centredLeft);g.drawText("LEVEL",141,129,83,19,Justification::centredLeft);
  for(int s=0;s<steps;s++){int x=235+s*39+(s/4)*4;g.setColour(s==p.activeStep.load()?accent():Colour(0xffa19f98));g.drawText(String(s+1),x,128,32,21,Justification::centred);}
  g.setColour(accent());g.setFont(Font(19.f,Font::bold));g.drawText(p.selectedKit()==0?"Bedroom":"Pop",28,479,375,24,Justification::centredLeft);
  g.setColour(Colour(0xffb4b1a9));g.setFont(12.f);g.drawText(p.selectedKit()==0?"Close-mic, muted snare, warm kick.":"Punchy studio kit.",28,508,375,18,Justification::centredLeft);
  g.drawText(p.samplesReady.load()?"GM MIDI  |  Click pads to audition":"Loading audio engine",28,529,380,18,Justification::centredLeft);
  for(int i=0;i<5;i++)g.drawText(knobLabels[i],418+i*90,461,76,16,Justification::centred);
 }
 void timerCallback()override{refresh();}
 void refresh(){
  auto a=accent();int k=p.selectedKit();bedroom.setToggleState(k==0,dontSendNotification);pop.setToggleState(k==1,dontSendNotification);
  automatic.setToggleState(p.param("auto")>.5f,dontSendNotification);preview.setToggleState(p.preview.load(),dontSendNotification);
  int step=p.activeStep.load();
  for(auto* b:{&bedroom,&pop,&automatic,&preview})b->setColour(TextButton::buttonOnColourId,a);
  for(int l=0;l<lanes;l++){
   int counter=p.padFlash[l].load();if(counter!=lastFlash[l]){lastFlash[l]=counter;glow[l]=4;}else if(glow[l]>0)--glow[l];
   pads[l].setColour(TextButton::buttonColourId,glow[l]?a.darker(.2f):Colour(0xff3a3b39));
   int bits=p.mask(k,l);
   for(int s=0;s<steps;s++){bool on=(bits&(1<<s))!=0;auto& b=grid[l][s];Colour c=on?a:Colour(s%4==0?0xff484b48:0xff343635);
    if(step==s)c=c.brighter(on?.29f:.30f);b.setColour(TextButton::buttonColourId,c);
   }
  }
  repaint();
 }
};
AudioProcessorEditor* Drums::createEditor(){return new DrumsEditor(*this);}
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Drums();}
