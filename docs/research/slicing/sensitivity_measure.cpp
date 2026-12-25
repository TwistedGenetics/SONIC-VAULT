#include "BreakGenerator.h"
#include "sv/dsp/Onsets.h"
#include <cstdio>
namespace br = svtest::breaks;
// 4 bars of 16 steps at 170 BPM, snare hits; level per step cycles 0,-6,-12,-18,-24,-30 dB (seeded order), room to breathe
int main(){
 const double lv[6]={0,-6,-12,-18,-24,-30};
 for (br::Kind kind : {br::Kind::snare, br::Kind::kick, br::Kind::hat}) for (double noise : {-90.,-60.,-45.}) {
  const int rate=44100; const double step=60./170/2; const int hits=48; br::Rng rng(77);
  std::vector<double> l((std::size_t)((hits*step+.5)*rate)),r(l.size()); std::vector<std::pair<std::int64_t,int>> truth;
  for(int i=0;i<hits;++i){int k=(i*5+i/6)%6; auto at=(std::int64_t)((.05+i*step)*rate); br::addHit(l,r,{at,kind,std::pow(10,lv[k]/20)},rate,rng); truth.push_back({at,k});}
  double peak=0; for(auto v:l)peak=std::max(peak,std::abs(v));
  std::vector<float> a(l.size()),b(l.size()); double nz=std::pow(10,noise/20);
  for(std::size_t i=0;i<l.size();++i){a[i]=(float)(.5*l[i]/peak+nz*rng.symmetric()); b[i]=(float)(.5*r[i]/peak+nz*rng.symmetric());}
  const float* p[2]={a.data(),b.data()}; sv::dsp::PlanarView v{p,2,(std::int64_t)a.size()};
  std::printf("%s, noise %.0f dBFS: 8 hits at each of 0 -6 -12 -18 -24 -30 dB\n",kind==br::Kind::snare?"snare":kind==br::Kind::kick?"kick":"hat",noise);
  const char* names[3]={"now","A linear","B geometric"};
  for(int rule=0;rule<3;++rule) for(double s:{0.,.25,.5,.75,1.}){ if(rule&&s>=.5)continue;
   double delta=rule==1?.02+(.5-s)*2*.48:.02*std::pow(25.,1-2*s); sv::dsp::OnsetParams q; q.sensitivity=rule?(.04-delta)/.04:s; int found[6]={},extra=0,n=0;
   for(auto&o:sv::dsp::detectOnsets(v,rate,q)){++n;bool hit=false;for(auto&t:truth)if(std::abs(o.frame-t.first)<.015*rate){++found[t.second];hit=true;break;}if(!hit)++extra;}
   int all=0;for(int k:found)all+=k; std::printf("  %-11s %3.0f: %2d points, %2d of 48 hits found, %2d missed, %2d false; per level %d %d %d %d %d %d\n",names[rule],s*100,n,all,48-all,extra,found[0],found[1],found[2],found[3],found[4],found[5]);
  }}
 puts("24 generated breaks: points at slider 0 10 25 40 50 | A linear | B geometric; nested = every lower set inside the set at 50");
 for(auto&b:br::evaluationSet(1)){std::vector<const float*>p;for(auto&c:b.pcm)p.push_back(c.data());sv::dsp::PlanarView v{p.data(),(int)p.size(),(std::int64_t)b.pcm[0].size()};
  auto at50=sv::dsp::detectOnsets(v,b.rate,{}); bool nested=true; printf("  %-58s",b.name.c_str());
  for(int rule=1;rule<3;++rule){printf(" |");for(double s:{0.,.1,.25,.4,.5}){double delta=rule==1?.02+(.5-s)*2*.48:.02*std::pow(25.,1-2*s);sv::dsp::OnsetParams q;q.sensitivity=(.04-delta)/.04;auto on=sv::dsp::detectOnsets(v,b.rate,q);for(auto&o:on){bool in=false;for(auto&x:at50)in=in||x.frame==o.frame;nested=nested&&in;}printf(" %2d",(int)on.size());}}
  puts(nested?" nested":" NOT nested");}
}
