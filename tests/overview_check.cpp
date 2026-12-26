// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity-ng/CityOverview.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace CityOverview;
static void require(bool condition, const char* message) {
  if(!condition) throw std::runtime_error(message);
}
int main() {
  for(int n : {1, 48, 148, 398}) {
    const int w=width(n), h=height(n);
    const std::size_t pitch=4*w+16;
    std::vector<std::uint8_t> bytes(pitch*h,0);
    const auto start=std::chrono::steady_clock::now();
    for(int y=0;y<n;++y) for(int x=0;x<n;++x)
      tile(bytes.data(),pitch,n,x,y,{55,99,57,255});
    std::size_t pixels=0;
    for(int y=0;y<h;++y) {
      for(int x=0;x<w;++x) pixels+=bytes[y*pitch+x*4+3]!=0;
      for(std::size_t pad=w*4;pad<pitch;++pad) require(bytes[y*pitch+pad]==0,"row pitch exceeded");
    }
    require(pixels==std::size_t(n)*n*16,"overview tiles overlap or are missing");
    std::cout<<"PASS raster "<<n<<"x"<<n<<" ("<<pixels<<" pixels) "<<
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()
      <<" ms including scan\n";
  }
  for(int n:{50,150,400}) for(int x=-500;x<500;x+=19)
    for(int y=-500;y<500;y+=23) {
      const auto span=row(x,y,600,n);
      for(int i=0;i<=600;++i)
        require((i>=span.first && i<=span.last)==
                (x+i>0 && x+i<n-1 && y-i>0 && y-i<n-1),"clipped diagonal mismatch");
    }
  const Pixel green{55,99,57,255}, water{67,112,172,255}, road{101,105,110,255};
  require(tint(water,12000,0,0,false)==water,"water must stay open");
  require(tint(green,12000,58,0,false)[0]>tint(road,12000,18,0,false)[0],"snow covers trees more than road");
  require(tint(green,0,58,1000,false)[0]<green[0],"night tint");
  require(tint(green,0,58,0,false)==green,"thaw restores terrain");
  std::cout<<"PASS exact clipped scans, snow/water/road separation and night tint\n";
}
