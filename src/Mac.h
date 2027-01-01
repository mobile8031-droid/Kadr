// Minimal 64-bit ABI for Cocoa. All Objective-C sends use fixed argument types.
typedef void *O;
typedef unsigned long W;
typedef signed char B;
typedef const char *Text;
typedef void (*Action)(void);

extern O sel_registerName(Text);
extern O objc_getClass(Text);
extern O objc_getProtocol(Text);
extern O objc_allocateClassPair(O,Text,W);
extern void objc_registerClassPair(O);
extern B class_addProtocol(O,O);
extern B class_addMethod(O,O,Action,Text);
extern O CGImageSourceCreateWithURL(O,O);
extern O CGImageSourceCreateThumbnailAtIndex(O,W,O);
extern O CGImageSourceCopyPropertiesAtIndex(O,W,O);
extern O const kCGImagePropertyPixelWidth;
extern O const kCGImagePropertyPixelHeight;
extern void CGImageRelease(O);
extern void CFRelease(O);
extern O const kCGImageSourceCreateThumbnailFromImageAlways;
extern O const kCGImageSourceCreateThumbnailWithTransform;
extern O const kCGImageSourceThumbnailMaxPixelSize;
extern O const NSFileSystemNumber;
extern O const NSFileSystemFileNumber;
extern O const NSFileModificationDate;
extern O const NSURLAddedToDirectoryDateKey;
extern O const NSFileSize;
extern O const NSFileType;
extern O const NSFileTypeRegular;
extern O const NSFileTypeDirectory;
extern O const AVPlayerItemDidPlayToEndTimeNotification;

#ifdef CODEGEN
extern void objc_msgSend(void);
#else
extern void sendCocoa(void) __asm__("_objc_msgSend");
#define objc_msgSend sendCocoa
#endif
#define msg(T,...) ((T(*)(O,O,##__VA_ARGS__))(void*)objc_msgSend)
#define sel(s) sel_registerName(s)
#define cls(s) objc_getClass(s)
#define method(c,s,f,t) class_addMethod(c,sel(s),(Action)f,t)

static O get(O x,Text s){return msg(O)(x,sel(s));}
static O one(O x,Text s,O a){return msg(O,O)(x,sel(s),a);}
static O two(O x,Text s,O a,O b){return msg(O,O,O)(x,sel(s),a,b);}
static O three(O x,Text s,O a,O b,O c){return msg(O,O,O,O)(x,sel(s),a,b,c);}
static O byNumber(O x,Text s,W a){return msg(O,W)(x,sel(s),a);}
static void run(O x,Text s){msg(void)(x,sel(s));}
static void put(O x,Text s,O a){msg(void,O)(x,sel(s),a);}
static void put2(O x,Text s,O a,O b){msg(void,O,O)(x,sel(s),a,b);}
static void put3(O x,Text s,O a,O b,O c){msg(void,O,O,O)(x,sel(s),a,b,c);}
static W value(O x,Text s){return msg(W)(x,sel(s));}
static void setNum(O x,Text s,W n){msg(void,W)(x,sel(s),n);}
static void flag(O x,Text s,B a){msg(void,B)(x,sel(s),a);}
static B yes(O x,Text s){return msg(B)(x,sel(s));}
static B test(O x,Text s,O a){return msg(B,O)(x,sel(s),a);}
static B act(O x,Text s,O a,O b,O c){return msg(B,O,O,O)(x,sel(s),a,b,c);}
static O str(Text s){return msg(O,Text)(cls("NSString"),sel("stringWithUTF8String:"),s);}
static O number(W n){return byNumber(cls("NSNumber"),"numberWithUnsignedInteger:",n);}
static O boolean(B b){return msg(O,B)(cls("NSNumber"),sel("numberWithBool:"),b);}
static O alloc(O c){return get(c,"alloc");}
static O autoObj(O x){return get(x,"autorelease");}
#ifdef CODEGEN
static void reply(O block,O result,O error);
static O makeWindow(O o);
static O makeView(O o,O configuration);
static void minSize(O w);
static W audioMilliseconds(O p,O selectorName);
static void audioSetTime(O p,W ms);
static void audioSetVolume(O p,W percent);
static void audioWindow(O w,B compact);
static void layoutVideoView(O v,W x,W y,W w,W h);
#else
typedef struct { double x,y,width,height; } Rect;
typedef struct { double width,height; } Size;
typedef struct { O isa; int flags,reserved; void (*invoke)(O,O,O); } ReplyBlock;
static void reply(O block,O result,O error){
    ((ReplyBlock*)block)->invoke(block,result,error);
}
static O makeWindow(O o){
    Rect frame = {0,0,1120,750};
    return msg(O,Rect,W,W,B)(o,sel("initWithContentRect:styleMask:backing:defer:"),frame,15,2,0);
}
static O makeView(O o,O configuration){
    Rect frame = {0,0,1120,750};
    return msg(O,Rect,O)(o,sel("initWithFrame:configuration:"),frame,configuration);
}
static void layoutVideoView(O v,W x,W y,W w,W h){
    Rect frame = {(double)x,(double)y,(double)w,(double)h};
    msg(void,Rect)(v,sel("setFrame:"),frame);
}
static W audioMilliseconds(O p,O selectorName){
    Text name=msg(Text)(selectorName,sel("UTF8String"));
    double seconds=msg(double)(p,sel(name));
    return seconds>=0 && seconds<100000000 ? (W)(seconds*1000) : 0;
}
static void audioSetTime(O p,W ms){msg(void,double)(p,sel("setCurrentTime:"),(double)ms/1000);}
static void audioSetVolume(O p,W percent){msg(void,float)(p,sel("setVolume:"),(float)percent/100);}
static void audioWindow(O w,B compact){
    Size minimum={compact?360:640,compact?400:420};
    Size target={compact?460:1120,compact?440:750};
    msg(void,Size)(w,sel("setContentMinSize:"),minimum);
    msg(void,Size)(w,sel("setContentSize:"),target);
}
static void minSize(O w){
    Size size = {640,420};
    msg(void,Size)(w,sel("setContentMinSize:"),size);
}
#endif
