#include <catch2/catch_test_macros.hpp>
#include "TemporaryProcessor.h"
#include "PluginEditor.h"
#include <iostream>
#include <cstring>
using namespace gate1;
TEST_CASE("Gate1 opening operator controls from createEditor","[mark134]"){
 juce::ScopedJuceInitialiser_GUI init;
 REQUIRE(juce::MessageManager::getInstance()->isThisTheMessageThread());
 host::TemporaryProcessor p,ref;
 auto set=[](PluginProcessor& q,const char* id,float plain){
  auto* par=q.parameterState().getParameter(id); REQUIRE(par);
  par->setValueNotifyingHost(par->convertTo0to1(plain));
 };
 auto prepare=[](PluginProcessor& q,int rate,bool stereo){
  juce::AudioProcessor::BusesLayout layout;
  auto c=stereo?juce::AudioChannelSet::stereo():juce::AudioChannelSet::mono();
  layout.inputBuses.add(c);layout.inputBuses.add(juce::AudioChannelSet::disabled());layout.outputBuses.add(c);
  REQUIRE(q.setBusesLayout(layout));q.setRateAndBufferSizeDetails(rate,256);q.prepareToPlay(rate,256);
 };
 for(auto*q:{&p,&ref}){set(*q,"gate_style",1);prepare(*q,48000,false);}
 std::unique_ptr<juce::AudioProcessorEditor> owner(p.createEditor());
 auto* e=dynamic_cast<PluginEditor*>(owner.get()); REQUIRE(e);
 auto& a=e->panel;
 auto click=[](juce::TextButton& b){REQUIRE(bool(b.onClick));b.onClick();};
 auto marks=[&](int w,int we,int b,int be){
  int v[]={w,we,b,be};for(int i=0;i<4;i++)a.fields[i].setText(juce::String(v[i]),false);
  click(a.show);std::cout<<a.status.getText()<<std::endl;};
 auto save=[&]{juce::MemoryBlock m;p.getStateInformation(m);return m;};
 auto initial=save();auto settings=p.heldSettings();auto undo=p.session().editHistory().undoSteps();
 auto unchanged=[&]{CHECK(p.heldSettings()==settings);CHECK(p.session().editHistory().undoSteps()==undo);CHECK(save()==initial);};
 auto feed=[&](std::string kind,int blocks=1125,bool compare=false){
  juce::AudioBuffer<float>x(1,256),y(1,256);juce::MidiBuffer m;bool same=true;
  for(int j=0;j<blocks;j++){
   for(int i=0;i<256;i++){
    int k=j*256+i,t=k%48000;
    double db=(t>=12000&&t<16800)?-37:-54;
    if(kind=="tail"&&t>=6960&&t<11760)db=-18;
    if(kind=="steady")db=-27;
    if(kind=="near"&&db==-54)db=-42;
    if(kind=="quiet")db-=32;
    if(kind=="louder")db=-14;
    float v=float((k%2?1:-1)*std::pow(10.,db/20));
    if(kind=="clip"&&k==280000)v=1;
    x.setSample(0,i,v);y.setSample(0,i,v);
   }
   if(kind=="bypass")p.processBlockBypassed(x,m);else p.processBlock(x,m);
   if(compare){ref.processBlock(y,m);same&=std::memcmp(x.getReadPointer(0),y.getReadPointer(0),256*sizeof(float))==0;}
  }
  if(compare)CHECK(same);a.refresh();
 };
 click(e->marksButton); REQUIRE(a.isVisible());click(a.arm); REQUIRE(a.token!=0);
 feed("good",500,true);click(a.cancel);CHECK_FALSE(a.token);CHECK(a.frozen.empty());unchanged();
 click(e->marksButton);click(a.arm);feed("good",1125,true);REQUIRE(a.frozen.size()==288000);
 click(a.show);CHECK_FALSE(a.result);
 marks(250,350,300,500);CHECK_FALSE(a.result);
 CHECK(a.status.getText() == "Marks must be disjoint, each at least 20 ms within 0-6000.");
 marks(250,350,500,6100);CHECK_FALSE(a.result);
 marks(250,350,750,990);REQUIRE(a.result);CHECK(std::abs(a.result->thresholdDb+42.5)<.001);
 unchanged();feed("louder",1,true);CHECK_FALSE(a.result);CHECK_FALSE(a.token);
 for(auto kind:{"tail","steady","near","quiet","clip"}){
  INFO(kind);click(a.arm);feed(kind);marks(250,350,750,990);CHECK_FALSE(a.result);unchanged();
 }
 click(a.arm);feed("good");marks(250,350,750,990);REQUIRE(a.result);
 set(p,"input_gain",2);set(p,"input_gain",0);a.refresh();CHECK_FALSE(a.result);
 click(a.arm);feed("bypass",1);CHECK_FALSE(a.token);
 click(a.arm);p.setStateInformation(initial.getData(),int(initial.getSize()));a.refresh();CHECK_FALSE(a.token);
 for(auto id:{"detection_source","gate_lookahead_on","global_bypass","key_high_pass_on"}){
  set(p,id,1);click(a.arm);CHECK_FALSE(a.token);set(p,id,0);
 }
 prepare(p,44100,false);click(a.arm);CHECK_FALSE(a.token);
 prepare(p,48000,true);click(a.arm);CHECK_FALSE(a.token);
 prepare(p,48000,false);click(a.arm);feed("good");marks(250,350,750,990);REQUIRE(a.result);
 p.session().selectCompareSide(plugkit::ui::CompareSide::B);
 p.session().selectCompareSide(plugkit::ui::CompareSide::A);
 a.refresh();CHECK_FALSE(a.result);
 owner.reset();CHECK(p.observation.request.load()==0);
}
