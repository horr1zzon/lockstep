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
int main(int c,char**v){ if(getenv("PAD")) OT_PAD=atoi(getenv("PAD")); if(getenv("BEAM")) OT_BEAM=atoi(getenv("BEAM")); if(getenv("TK")) OT_TAILK=atof(getenv("TK")); FILE*f=fopen(v[1],"rb"); int W,H; fread(&W,4,1,f); fread(&H,4,1,f); std::vector<BYTE> px((size_t)W*H*4); fread(px.data(),1,px.size(),f); fclose(f);
 float s; std::wstring r=ocrCodeTpl(px.data(),W,H,&s); printf("code: [%ls] %.2f\n", r.c_str(), s); }
