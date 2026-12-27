// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity-ng/WaterVisual.hpp"
#include "lincity-ng/RailVisual.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
static void require(bool v,const char* text){if(!v) throw std::runtime_error(text);}
int main() {
  using namespace WaterVisual;
  require(frame(0)==frame(period) && frame(-125)==frames-1,"wave clock does not loop");
  int moving=0,wet=0;
  for(int mask=0;mask<16;++mask)
    for(int f=0;f<frames;++f)
      for(int y=0;y<height;++y)
        for(int x=0;x<width;++x) {
          auto p=pixel(mask,f,x,y);
          const float sx=(x+.5f)/width-.5f,sy=(y+.5f)/height;
          if(sy+sx<0 || sy+sx>1 || sy-sx<0 || sy-sx>1)
            require(p[3]==0,"wave covers land outside tile");
          require(p[3]<=220,"opaque foam");
          if(mask==0) require(p[3]<=23,"open water has shore foam");
          if(mask && p[3]>65) ++wet;
          if(mask && p!=pixel(mask,(f+1)%frames,x,y)) ++moving;
        }
  require(wet>1000 && moving>20000,"shore wave does not move");
  using namespace RailVisual;
  require(era(4,100,1)==Era::Steam && era(25,100,1)==Era::LateSteam,"early era incorrect");
  int heritage=0,electric=0,diesel=0;
  for(unsigned seed=0;seed<1000;++seed) {
    auto e=era(100,100,seed);
    heritage+=steam(e);electric+=e==Era::Electric;diesel+=e==Era::Diesel;
    require(smoke(e)==(e!=Era::Electric),"exhaust on wrong type");
  }
  require(heritage>20 && heritage<90 && electric>500 && diesel>150,"late era diversity");
  for(int n=1;n<=65;++n) {
    int count=coaches(Era::Electric,n);
    float leg=n-count*spacing+1.8f;
    for(int i=0;i<=count;++i) {
      for(float end : {leg,2*leg}) {
        auto before=position(n,count,i,end-.001f),after=position(n,count,i,end+.001f);
        require(std::abs(before.segment+before.fraction-after.segment-after.fraction)<.01f,
                "train teleports at terminus");
      }
      for(float t=0;t<2*leg;t+=.19f) {
        auto p=position(n,count,i,t);
        require(p.segment>=0 && p.segment<n && p.fraction>=0 && p.fraction<=1,"train leaves track");
        if(i) {
          auto predecessor=position(n,count,i-1,t);
          require(std::abs(predecessor.segment+predecessor.fraction-p.segment-p.fraction-spacing)<.001f,
                  "coach spacing incorrect");
        }
      }
    }
  }
  std::cout << "PASS 384 water mask/phase combinations, bounds, train era diversity, coach spacing and endpoint continuity\n";
}
