#pragma once
#include "gate1/Settings.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace gate1 {
// One writer. Only editor starts a generation or borrows a sealed capture.
// Audio never reuses a sealed buffer until the editor explicitly rearms.
struct Observation final : juce::AudioProcessorListener {
 static constexpr int N=288000;
 std::vector<float> audio=std::vector<float>(N);
 std::atomic<unsigned> epoch{1},request{0},sealed{0};
 unsigned active=0; int used=0,after=0; float peak=0,later=0;
 void invalidate(){++epoch;}
 int thresholdIndex = -1;
 std::atomic<unsigned> thresholdWrites { 0 };
 void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
 {
     if (index == thresholdIndex) ++thresholdWrites;
     invalidate();
 }
 void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { invalidate(); }
 void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { invalidate(); }
 void audioProcessorChanged(juce::AudioProcessor*,const ChangeDetails& d) override {if(d.programChanged||d.parameterInfoChanged||d.latencyChanged)invalidate();}
 static bool supported(const Settings&s){
  return s.style==plugkit::dynamics::GateStyle::Clean && s.gateMode==plugkit::dynamics::GateMode::Gate &&
   s.detectionSource==plugkit::dynamics::DetectionSource::Internal&&!s.globalBypass&&!s.lookaheadOn&&!s.keyListen&&
   !s.keyHighPassOn&&!s.keyLowPassOn&&s.inputGainDb==0&&s.inputPan==0;
 }
 void push(const float*x,int n,bool allowed){
  const auto g=request.load();
  if(!g||epoch.load()!=g)return;
  if(!allowed){invalidate();return;}
  if(g!=active){active=g;used=after=0;peak=later=0;}
  for(int i=0;i<n;i++){
   const float a=std::abs(x[i]);
   if(used<N){
    audio[used++]=x[i];peak=std::max(peak,a);
    if(used==N)sealed.store(g);
   }else{
    later=std::max(later,a);
    if(!std::isfinite(a)||a>=1||a>peak*1.12201845f){invalidate();return;}
    if(++after==N){if(later*1.12201845f<peak){invalidate();return;}after=0;later=0;}
   }
  }
 }
};
}
