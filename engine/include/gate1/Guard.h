#pragma once
// Clean internal mono, unity input, no filters/lookahead. Compare held dB
// with fresh key peaks on the same unbroken timeline. No inferred events.
inline bool isolated(std::span<const float> held,std::span<const float> fresh,size_t first,size_t end){
 if(held.size()!=fresh.size()||first>=end||end>held.size())return false;
 double h=-150,v=-150;
 for(auto i=first;i<end;++i){
  if(!std::isfinite(held[i])||!std::isfinite(fresh[i]))return false;
  h=std::max(h,double(held[i]));v=std::max(v,double(fresh[i]));
 }
 return std::abs(h-v)<=0.001;
}
