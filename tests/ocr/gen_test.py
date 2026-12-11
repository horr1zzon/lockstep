src=open('/home/claude/lockstep/src/friends/detect.inc',encoding='utf-8').read().split('\n')
def find(pat): return next(i for i,l in enumerate(src) if l.startswith(pat))+1
a=find('static const int GL_W'); g0=find('static const char* GLYPHS_BUILTIN'); gp=find('static bool glyphParse'); ink=find('static thread_local int t_inkMin'); lfs=find('static int learnFromShot'); gc=find('static bool grabCorner'); cv=find('static bool compassVisible'); rt=find('static DWORD WINAPI raidThread')
def L(x,y): return '\n'.join(src[x-1:y])
old=open('/home/claude/lockstep/tests/ocr/ocr_test.cpp').read(); hdr=old[:old.index('static const int GL_W')]
body=L(a,a+10).replace('static void glyphPath(wchar_t* p) { swprintf(p, MAX_PATH, L"%ls\\\\raid_glyphs2.txt", g_cfgDir); }','')
gl=L(gp,ink-1); i0=gl.index('    wchar_t p[MAX_PATH];'); i1=gl.index('    fclose(f);\n}',i0)+len('    fclose(f);\n'); gl=gl[:i0]+gl[i1:]
a2=gl.index('static void glyphsSave() {'); b2=gl.index('\n}\n',a2)+3; gl=gl[:a2]+gl[b2:]
code=hdr+body+'\n'+L(g0,gp-1)+'\n'+gl+'\n'+L(ink,lfs-1)+'\n'+L(gc,gc+6)+'\n'+L(cv,rt-1)+'''
int main(int c, char**v){ FILE*f=fopen(v[1],"rb"); fread(&IW,4,1,f); fread(&IH,4,1,f); IMG.resize((size_t)IW*IH*4); fread(IMG.data(),1,IMG.size(),f); fclose(f);
 glyphsLoad(); std::vector<BYTE> px; int w,h; if(c>2){px=IMG;w=IW;h=IH;} else grabCorner(nullptr,px,w,h); std::wstring s=ocrCode(px.data(),w,h); printf("code: [%ls] compass %d\\n", s.c_str(), compassVisible(nullptr)); return 0; }'''
open('/home/claude/lockstep/tests/ocr/ocr_test.cpp','w').write(code)
