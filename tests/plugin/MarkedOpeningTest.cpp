#include <catch2/catch_test_macros.hpp>
#include "TemporaryProcessor.h"
#include "PluginEditor.h"
#include <iostream>
#include <cstring>
using namespace gate1;
namespace
{
struct ThresholdProbe final : juce::AudioProcessorListener
{
    PluginProcessor& processor;
    int starts = 0, writes = 0, ends = 0;
    bool onlyThreshold = true;
    std::function<void()> onBegin, onValue, onEnd;

    explicit ThresholdProbe (PluginProcessor& owner) : processor (owner) { processor.addListener (this); }
    ~ThresholdProbe() override { processor.removeListener (this); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override
    {
        onlyThreshold &= index == processor.observation.thresholdIndex;
        if (++starts == 1 && onBegin) onBegin();
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
    {
        onlyThreshold &= index == processor.observation.thresholdIndex;
        if (++writes == 1 && onValue) onValue();
    }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override
    {
        onlyThreshold &= index == processor.observation.thresholdIndex;
        if (++ends == 1 && onEnd) onEnd();
    }
};
}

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
 SECTION ("Apply changes only Threshold in the selected slot")
 {
     auto& session = p.session();
     session.selectCompareSide (plugkit::ui::CompareSide::B);
     set (p, "gate_hysteresis", 8);
     set (p, "gate_hold", 70);
     const auto prior = p.heldSettings();
     auto& history = session.editHistory();
     const int depth = history.undoSteps();
     click (e->marksButton);
     click (a.arm);
     feed ("good");
     marks (250, 350, 750, 990);
     REQUIRE (a.result);
     REQUIRE (a.apply.isEnabled());
     CHECK (a.apply.getTitle() == "Apply Threshold");
     CHECK (a.status.getText().contains ("quieter"));
     CHECK (p.heldSettings() == prior);
     auto target = prior;
     target.thresholdDb = -42.5;
     {
         ThresholdProbe probe (p);
         click (a.apply);
         REQUIRE (p.heldSettings() == target);
         CHECK_FALSE (a.apply.isEnabled());
         click (a.apply);
         CHECK (history.undoSteps() == depth + 1);
         const auto applied = save();
         host::TemporaryProcessor restored;
         restored.setStateInformation (applied.getData(), static_cast<int> (applied.getSize()));
         CHECK (restored.heldSettings() == target);
         CHECK_FALSE (restored.session().editHistory().canUndo());
         owner.reset();
         owner.reset (p.createEditor());
         history.undo();
         CHECK (p.heldSettings() == prior);
         CHECK (history.undoSteps() == depth);
         history.redo();
         CHECK (p.heldSettings() == target);
         CHECK (probe.starts == 3);
         CHECK (probe.writes == 3);
         CHECK (probe.ends == 3);
         CHECK (probe.onlyThreshold);
     }
     session.selectCompareSide (plugkit::ui::CompareSide::A);
     CHECK (p.heldSettings() == settings);
     session.selectCompareSide (plugkit::ui::CompareSide::B);
     CHECK (p.heldSettings() == target);
 }
 SECTION ("Host owns Threshold on reentry including a same-value gesture end")
 {
     for (int phase : { 0, 1, 2, 3 })
     {
         INFO ("phase " << phase);
         set (p, "gate_threshold", -40);
         click (e->marksButton);
         click (a.arm);
         feed ("good");
         marks (250, 350, 750, 990);
         REQUIRE (a.result);
         ThresholdProbe probe (p);
         const auto automate = [&] { set (p, "gate_threshold", -30); };
         if (phase == 0) probe.onBegin = automate;
         if (phase == 1) probe.onValue = automate;
         if (phase == 2) probe.onEnd = automate;
         if (phase == 3) probe.onEnd = [&] {
             auto& t = *p.parameterState().getParameter ("gate_threshold");
             t.setValueNotifyingHost (t.getValue());
         };
         click (a.apply);
         CHECK (probe.starts == 1);
         CHECK (probe.ends == 1);
         CHECK (probe.writes == (phase == 0 ? 1 : 2));
         CHECK (p.session().editHistory().undoSteps() == undo);
         p.session().editHistory().undo();
         CHECK (p.heldSettings().thresholdDb == (phase == 3 ? -42.5 : -30.0));
     }
 }
 SECTION ("Stale or changed marks cannot dispatch even before the timer")
 {
     click (e->marksButton);
     for (int event : { 0, 1, 2, 3, 4, 5 })
     {
         INFO ("event " << event);
         click (a.arm);
         feed ("good");
         marks (250, 350, 750, 990);
         REQUIRE (a.result);
         auto& t = *p.parameterState().getParameter ("gate_threshold");
         if (event == 0) a.fields[0].setText ("275", false);
         if (event == 1) t.setValueNotifyingHost (t.getValue());
         if (event == 2) p.setKeyListen (true);
         if (event == 3) t.beginChangeGesture();
         if (event == 4) click (a.arm);
         if (event == 5) p.setNonRealtime (true);
         ThresholdProbe probe (p);
         click (a.apply);
         CHECK (probe.starts == 0);
         CHECK (probe.writes == 0);
         if (event == 2) p.setKeyListen (false);
         if (event == 3) t.endChangeGesture();
         if (event == 5) p.setNonRealtime (false);
         unchanged();
     }
 }
 SECTION ("Capture, preview and recapture preserve live settings")
 {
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
  INFO(kind);click(a.arm);feed(kind);marks(250,350,750,990);CHECK_FALSE(a.result);CHECK_FALSE(a.apply.isEnabled());click(a.apply);unchanged();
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
}
