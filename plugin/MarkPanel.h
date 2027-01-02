#pragma once
#include "PluginProcessor.h"
#include "gate1/OpeningReplay.h"
#include "Marks.h"
#include "OpeningEdit.h"
#include <array>
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Tokens.h"
namespace gate1 {
struct MarkPanel final:juce::Component,private juce::Timer{
 PluginProcessor& p; Observation& obs; unsigned token=0; int side=0;
 juce::TextButton arm{"Capture 6 s"},cancel{"Cancel"},show{"Preview opening"},apply{"Apply Threshold"};
 juce::TextEditor fields[4];juce::Label status;
 std::vector<float> frozen;std::optional<Opening> result;
 std::array<juce::String, 4> reviewedMarks;
 void discard() { result.reset(); apply.setEnabled (false); }
 void commit()
 {
     if (! juce::MessageManager::existsAndIsCurrentThread() || ! result) return;
     auto& history = p.session().editHistory();
     if (! current() || history.isEditing() || frozen.size() != Observation::N)
         return clear ("Expired. Recapture and preview again.");
     for (size_t i = 0; i < reviewedMarks.size(); ++i)
         if (fields[i].getText() != reviewedMarks[i])
         {
             discard();
             return message ("Marks changed. Preview again.");
         }
     auto& threshold = *p.parameterState().getParameter (parameters::thresholdId);
     const auto before = threshold.getValue();
     const auto after = threshold.convertTo0to1 (static_cast<float> (result->thresholdDb));
     if (juce::exactlyEqual (before, after))
         return clear ("Threshold already set. No changes.");
     const OpeningEdit edit { p, threshold, before, after, token, side };
     discard();
     juce::Component::SafePointer<MarkPanel> panel (this);
     const bool applied = history.performGuarded (edit);
     if (panel != nullptr)
         panel->clear (applied ? "Threshold applied. Undo restores it. Later quieter events may be missed."
                               : "Edit interrupted. Check automation and recapture.");
 }
 bool current() const{return token&&obs.epoch.load()==token&&p.session().compareRevision()==side;}
 void message(juce::String s){status.setText(s,juce::dontSendNotification);}
 void clear(juce::String s){obs.request=0;obs.invalidate();token=0;discard();frozen.clear();message(s);repaint();}
 void refresh(){
  if(!token)return;
  if(!current()){clear("Expired. Check level and routing, then recapture.");return;}
  if(frozen.empty()&&obs.sealed.load()==token){
   frozen=obs.audio;
   if(!current()){clear("Expired. Recapture.");return;}
   message("6 s sealed. Mark the quietest wanted event and separate background.");repaint();
  }
 }
 void timerCallback() override{refresh();}
 void review(){
  refresh();discard();
  if(!current()||frozen.empty()){message("Capture 6 s before marking.");return;}
  int t[4];for(int i=0;i<4;i++){
   auto v=fields[i].getText();
   if(v.isEmpty()||!v.containsOnly("0123456789")){message("Enter all four times in ms.");return;}
   t[i]=v.getIntValue();
  }
  if(!validMarks(t[0],t[1],t[2],t[3])){message("Marks must be disjoint, each at least 20 ms within 0-6000.");return;}
  using M=plugkit::learn::Mark;
  M w{size_t(t[0])*48,size_t(t[1])*48},b{size_t(t[2])*48,size_t(t[3])*48};
  auto observation=plugkit::learn::measure(frozen,48000,6);
  if(observation.quality!=plugkit::learn::Quality::measured||observation.anchor< -50||observation.aboveMinus60<20){
   message("Invalid, clipped or quiet. Recapture at a usable level.");return;
  }
  auto decision=replayOpening(frozen,{&w,1},{&b,1});
  if(!current()){clear("Expired. Recapture.");return;}
  if(!decision){message("Recapture isolated wanted and background away from tails or overlap.");return;}
  result=decision;
  for (size_t i = 0; i < reviewedMarks.size(); ++i) reviewedMarks[i] = fields[i].getText();
  apply.setEnabled (true);
  using plugkit::ui::valueText::signedDb;
  message("Opening only " + signedDb (result->thresholdDb, { .decimals = 2 })
          + " | separation " + signedDb (result->separationDb, { .decimals = 2, .plus = false })
          + ". Later quieter events may be missed. Close follows Threshold. Hysteresis and timing stay fixed.");
 }
 MarkPanel(PluginProcessor& processor):p(processor),obs(p.observation){
  for(auto*b:{&arm,&cancel,&show,&apply})addAndMakeVisible(*b);
  staple::setHelp (arm, "Capture six continuous seconds. Mark both intervals on the same frozen waveform.", "Capture 6 s");
  staple::setHelp (cancel, "Discard the capture and preview. Gate settings stay unchanged.", "Cancel");
  staple::setHelp (show, "Preview only. Nothing is applied. If the marks are unclear, recapture with clearer separation.", "Preview opening");
  staple::setHelp (apply, "Set Gate Threshold only. Close follows Threshold. Undo restores the previous setting. Later quieter events may be missed.", "Apply Threshold");
  apply.setTitle ("Apply Threshold");
  apply.setEnabled (false);
  apply.onClick = [this] { commit(); };
  addAndMakeVisible(status);
  int j=0;for(auto& e:fields){addAndMakeVisible(e);e.setInputRestrictions(4,"0123456789");
   e.setTitle(juce::String(j<2?"Wanted":"Background")+(j%2?" end ms":" start ms"));++j;
   e.onTextChange=[this]{discard();if(!frozen.empty())message("Marks changed. Preview again.");};}
  staple::setHelp (fields[0], "Enter the start of the quietest event you want to open the gate, in ms.");
  staple::setHelp (fields[1], "End the wanted interval at least 20 ms after its start, within the capture.");
  staple::setHelp (fields[2], "Start a separate background-only interval in ms, clear of wanted sounds and their tails.");
  staple::setHelp (fields[3], "End the background interval after at least 20 ms, without overlapping the wanted interval.");
  arm.onClick=[this]{
   clear("Capturing one continuous 6 s passage...");
   for(auto&e:fields)e.clear();
   if(p.getSampleRate()!=48000||p.getMainBusNumInputChannels()!=1||!Observation::supported(p.heldSettings())||p.isNonRealtime()){
    message("Requires mono 48 kHz, Clean Gate, internal unity key, filters, bypass and lookahead off.");return;}
   side=p.session().compareRevision();token=obs.epoch.load();obs.request=token;
  };
  cancel.onClick=[this]{clear("Cancelled. No changes.");setVisible(false);};
  show.onClick=[this]{review();};
  startTimerHz(20);
 }
 ~MarkPanel()override{stopTimer();obs.request=0;obs.invalidate();}
 void resized()override{
  arm.setBounds(10,8,118,28);show.setBounds(140,8,155,28);apply.setBounds(307,8,163,28);cancel.setBounds(482,8,105,28);
  for(int i=0;i<4;i++)fields[i].setBounds(12+i*115,155,103,26);
  status.setBounds(6,185,getWidth()-12,53);
 }
 void paint(juce::Graphics&g)override{
  g.fillAll (staple::LookAndFeel::surface (*this, staple::tokens::colour::bg0));
  g.setColour (staple::LookAndFeel::ink (*this, staple::tokens::colour::text1));
  g.drawText("0                        1                       2                        3                       4                        5                       6 s",10,106,600,20,juce::Justification::left);
  g.drawText("Wanted start / end (ms)                 Background start / end (ms)",12,130,510,20,juce::Justification::left);
  g.setColour (staple::LookAndFeel::accent (*this, staple::tokens::colour::curveMain));
  if(!frozen.empty())for(int i=0;i<600;i++){
    float m=0;for(int j=0;j<480;j++)m=std::max(m,std::abs(frozen[i*480+j]));
    int h=int(60*std::clamp((juce::Decibels::gainToDecibels(m,-80.f)+80)/80,0.f,1.f));g.fillRect(10+i,105-h,1,h);
  }
 }
};
}
