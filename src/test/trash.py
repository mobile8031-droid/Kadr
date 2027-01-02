"""Compile the actual file identity check, asynchronous move and completion logic.
Simulate Cocoa with a controlled worker and a main-thread completion queue.
No system Trash or filesystem operation is called by this mock.
"""
from pathlib import Path
import tempfile, subprocess, os
source = (Path(__file__).resolve().parents[1] / "Kadr.c").read_text()
identity = source[source.index("static B sameFile("):source.index("static B unchanged(")]
body = source[source.index("static void trash("):source.index("static void dispatch(")]
assert "question(" not in body and "removeItemAt" not in source
assert body.count("trashItemAtURL:resultingItemURL:error:") == 1
assert 'if(trashJob&&!is(cmd,"read")&&!is(cmd,"activatePreload")&&!is(cmd,"screen")&&!is(cmd,"videoOpen")&&!is(cmd,"videoClose")&&!is(cmd,"videoLayout")&&!is(cmd,"videoStatus")&&!is(cmd,"audioOpen")&&!is(cmd,"audioClose")&&!is(cmd,"audioStatus"))' in source
assert 'method(c,"finishMove:",finishMove,' in source
assert 'method(c,"movePhoto:",movePhoto,' in source
preamble = r"""
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef const char *O;
typedef unsigned long W;
typedef signed char B;
static O paths="array",shownPath="sample",shownStamp="stamp",folder="folder";
static O app="app",delegate="delegate",trashJob,trashReply,queued,completion,sessionName="sample";
static O NSFileType="type",NSFileTypeRegular="regular",NSFileSize="length",
         NSFileSystemNumber="device",NSFileSystemFileNumber="inode",NSFileModificationDate="date";
static W remaining=2,quitPending;
static int ok,moved,unlisted,forgotten,cleared,replies,quitReplies,copies,releases;
static O result,badKey,actualTarget,expectedTarget,slots[3];
static W count;
static pthread_t mainThread;
static int mainOnly(void){return pthread_equal(pthread_self(),mainThread);}
static int equal(O a,O b){return a&&b&&!strcmp(a,b);}
static int is(O a,O b){return equal(a,b);}
static O list(void){count=0;return "job";}
static void add(O a,O x){assert(equal(a,"job")&&count<3);slots[count++]=x;}
static O at(O a,W i){assert(equal(a,"job")&&i<count);return slots[i];}
static O number(W n){assert(n==7||n==9);return n==7?"7":"9";}
static W value(O n,O selector){return strtoul(n,0,10);}
static O get(O item,O selector){
    if(equal(selector,"copy")){assert(mainOnly());++copies;}
    return item;
}
static O two(O manager,O sel,O path,O ignored){
    assert(!mainOnly()&&equal(manager,"NSFileManager"));
    assert(equal(sel,"attributesOfItemAtPath:error:")&&equal(path,expectedTarget));
    return "now";
}
static O dict(O item,O key){
    if(equal(item,"now")&&equal(key,badKey))return "different";
    if(equal(key,NSFileType))return "regular";
    if(equal(item,"stamp")||equal(item,"now"))return key;
    return "different";
}
static int test(O item,O sel,O arg){return equal(item,arg);}
static O url(O x){return x;}
static O str(O x){return x;}
static O cls(O x){return x;}
static O sel(O x){return x;}
static O alloc(O x){return x;}
static O autoObj(O x){return x;}
static void run(O x,O s){
    if(equal(s,"release")){assert(mainOnly());releases++;}
    else assert(!mainOnly()&&equal(s,"drain"));
}
static int act(O manager,O name,O path,O out,O err){
    assert(!mainOnly()&&equal(manager,"NSFileManager"));
    assert(equal(name,"trashItemAtURL:resultingItemURL:error:"));
    assert(equal(path,expectedTarget)&&!out&&!err);
    actualTarget=path;moved++;return ok;
}
static void error(O block,O text){assert(mainOnly());result=text;}
static void reply(O block,O text,O failure){
    assert(mainOnly()&&equal(block,"reply")&&!!text!=!!failure);
    assert(!trashJob&&!trashReply);
    replies++;result=text?text:failure;
}
static void replace(O *data,O x){assert(mainOnly());*data=x;}
static void put2(O obj,O action,O method,O task){
    assert(mainOnly()&&obj==delegate&&equal(action,"performSelectorInBackground:withObject:"));
    assert(equal(method,"movePhoto:")&&task==trashJob&&!queued);queued=task;
}
static void flag(O obj,O name,B yes){
    assert(mainOnly()&&obj==app&&equal(name,"replyToApplicationShouldTerminate:")&&yes);
    quitReplies++;
}
static void forget(void){assert(mainOnly());forgotten++;sessionName=0;}
static void send_W(O obj,O name,W index,O obj2){
    assert(mainOnly() && obj==paths && equal(name,"replaceObjectAtIndex:withObject:"));
    assert(index==(equal(expectedTarget,"sample")?7:9));unlisted++;
}
static void send_O(O obj,O name,O method,O status,B wait){
    assert(!mainOnly() && obj==delegate && equal(name,"performSelectorOnMainThread:withObject:waitUntilDone:"));
    assert(!wait&&equal(method,"finishMove:")&&!completion);completion=status;
}
#define msg(T,X,...) send_##X
"""
tests = r"""
static void *worker(void *unused){
    movePhoto(delegate,0,queued);return 0;
}
static void start(O path,W index){
    expectedTarget=shownPath=path;shownStamp="stamp";result=0;
    trash("reply",path,index);
    assert(queued&&trashJob&&trashReply&&!result&&equal(slots[0],path)&&equal(slots[1],"stamp"));
}
static void finish(O expected){
    pthread_t t;
    int before=replies;
    assert(!pthread_create(&t,0,worker,0));assert(!pthread_join(t,0));
    assert(completion&&equal(completion,expected)&&replies==before);
    finishMove(delegate,0,completion);finishMove(delegate,0,completion);
    assert(replies==before+1&&equal(result,expected)&&!trashJob&&!trashReply);
    queued=0;completion=0;assert(copies==releases);
}
int main(void){
    mainThread=pthread_self();ok=1;
    assert(shouldQuit(0,0,0)==1);
    trash("reply","not-shown",7);assert(equal(result,"CHANGED")&&!queued);
    shownStamp=0;trash("reply","sample",7);assert(equal(result,"CHANGED")&&!queued);
    start(".Trash",7);finish("ALREADY_TRASHED");
    start(".Trashes",7);finish("ALREADY_TRASHED");
    O keys[]={NSFileType,NSFileSystemNumber,NSFileSystemFileNumber,NSFileSize,NSFileModificationDate};
    for(int i=0;i<5;i++){start("sample",7);badKey=keys[i];finish("CHANGED");}
    badKey=0;assert(moved==0&&unlisted==0&&remaining==2&&cleared==0);
    ok=0;start("sample",7);finish("TRASH");
    assert(moved==1&&!unlisted&&remaining==2&&shownPath&&shownStamp&&!forgotten&&!cleared);
    ok=1;start("sample",7);
    shownPath="neighbor";shownStamp="next-stamp";
    trash("other-reply","neighbor",9);assert(equal(result,"BUSY")&&equal(slots[0],"sample"));
    finish("trashed");
    assert(equal(actualTarget,"sample")&&moved==2&&unlisted==1&&remaining==1&&!forgotten&&cleared==0);
    assert(equal(shownPath,"neighbor")&&equal(shownStamp,"next-stamp"));
    start("neighbor",9);
    assert(shouldQuit(0,0,0)==2&&quitPending&&!quitReplies);
    finish("trashed");
    assert(equal(actualTarget,"neighbor")&&moved==3&&unlisted==2&&!remaining&&forgotten==1&&cleared==0);
    assert(!shownPath&&!shownStamp&&!quitPending&&quitReplies==1);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    binary=Path(temp)/"trash-test"
    subprocess.run([os.environ.get("CC","cc"),"-std=c11","-pthread","-Wall","-Werror","-O2","-x","c","-","-o",str(binary)],input=preamble+identity+body+tests,text=True,check=True)
    subprocess.run([str(binary)],check=True)
print("PASS: C worker with simulated Cocoa, five file identity checks, Trash guards, denial, stable target across reads, duplicate rejection, single reply, deferred quit, last item.")
