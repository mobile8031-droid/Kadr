from pathlib import Path
import tempfile, subprocess
source = Path("src/Kadr.c").read_text().split("static void openVideo",1)[1].split("\n}",1)[0]
with tempfile.TemporaryDirectory() as d:
    test = Path(d)/"mute.c"
    test.write_text(r'''
#include <assert.h>
#include <string.h>
typedef int O,W;
int player,playerView=1,shownPath,shownStamp,videoPath,videoIndex,plays,muted,soundOnStart;
#define stopVideo() (player=0)
#define attrs(x) 1
#define equal(...) 1
#define videoName(x) 1
#define error(...) assert(0)
#define one(...) (muted=0,plays+1)
#define replace(x,y) (*(x)=y)
#define put(...) ((void)0)
#define msg(...) ignore
#define ignore(...) ((void)0)
#define reply(...) ((void)0)
void flag(O p,char *s,int b){assert(p==plays+1 && !strcmp(s,"setMuted:"));muted=b;}
void run(O p,char *s){assert(p==plays+1 && !strcmp(s,"play") && muted==!soundOnStart);plays++;}
static void openVideo''' + source + '''
}
int main(void){
    openVideo(0,1,1);
    muted=0;
    openVideo(0,2,2);
    openVideo(0,1,1);
    assert(plays==3 && muted);
    soundOnStart=1;openVideo(0,2,2);assert(plays==4 && !muted);
    soundOnStart=0;openVideo(0,1,1);assert(plays==5 && muted);
}
''')
    subprocess.run(["cc",test,"-o",d+"/mute"],check=True)
    subprocess.run([d+"/mute"],check=True)
print("PASS: simulated player muted before first play, next after unmute, previous after mute, and optional startup sound")
