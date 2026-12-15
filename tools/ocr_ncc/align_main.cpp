#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
typedef unsigned char BYTE;
using std::min; using std::max;
#include "/home/claude/lockstep/src/friends/ocr_ncc.inc"
static float g_bestScore=-9; static std::string g_bestOut;
static void dump(const std::vector<float>& v,int w,int h,int hd,const char* s,const std::vector<int>& pos){
  // сохраняем кандидат: изображение и позиции; лучший по score выберем в main (последний вызов при лучшем hd перезапишется)
  char fn[64]; snprintf(fn,64,"/tmp/ocrp/al_%d.bin",hd); FILE*f=fopen(fn,"wb"); fwrite(&w,4,1,f); fwrite(&h,4,1,f); fwrite(v.data(),4,v.size(),f);
  int n=pos.size(); fwrite(&n,4,1,f); fwrite(pos.data(),4,n,f); fclose(f);
}
int main(int c,char**v){ FILE*f=fopen(v[1],"rb"); int W,H; fread(&W,4,1,f); fread(&H,4,1,f); std::vector<BYTE> px((size_t)W*H*4); fread(px.data(),1,px.size(),f); fclose(f);
 g_otForce=v[2]; g_otDump=dump; otInit(); int cc=(H+2)/4; float bv=-9; int bh=0;
 for(int hd=cc-2;hd<=cc+2;++hd){ if(hd<7)continue; float s; std::wstring r=otDecode(px.data(),W,H,hd,s); if(!r.empty()&&s>bv){bv=s;bh=hd;} }
 printf("%d %.3f\n",bh,bv); }
