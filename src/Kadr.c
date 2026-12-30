// Кадр 2.3 — macOS 12+. Single window, WebKit events on the main thread.
#include "Mac.h"
static O app,window,view,delegate,defaults,fm;
static O paths,descriptionFilter,pendingPaths,folder,shownPath,shownStamp;
static W album,remaining,ready,locked;
static void replace(O *slot,O obj){
    O old=*slot;
    *slot=get(obj,"retain");
    run(old,"release");
}
static O at(O list,W index){return byNumber(list,"objectAtIndex:",index);}
static W count(O list){return value(list,"count");}
static void add(O a,O b){put(a,"addObject:",b);}
static O list(void){return get(cls("NSMutableArray"),"array");}
static O url(O path){return one(cls("NSURL"),"fileURLWithPath:",path);}
static O dict(O d,O key){return one(d,"objectForKey:",key);}
static O attrs(O p){return two(fm,"attributesOfItemAtPath:error:",p,0);}
static B equal(O x,O y){return test(x,"isEqual:",y);}
static B is(O x,Text y){return test(x,"isEqualToString:",str(y));}
static B kind(O o,Text s){return test(o,"isKindOfClass:",cls(s));}
static O nameOf(O path){return get(path,"lastPathComponent");}
static O concat(O a,O b){return one(a,"stringByAppendingString:",b);}
static void evalJS(Text js){put2(view,"evaluateJavaScript:completionHandler:",str(js),0);}
static O setting(Text s){return one(defaults,"stringForKey:",str(s));}
static void store(O x,Text key){put2(defaults,"setObject:forKey:",x,str(key));}
static void forget(void){
    put(defaults,"removeObjectForKey:",str("LastName"));
    put(defaults,"removeObjectForKey:",str("LastDirectory"));
}
static void error(O block,Text reason){reply(block,0,str(reason));}
static void cancel(O block){reply(block,get(cls("NSNull"),"null"),0);}
static O pickDirectory(B saving){
    O panel=get(cls("NSOpenPanel"),"openPanel");
    flag(panel,"setCanChooseDirectories:",1);
    flag(panel,"setCanChooseFiles:",0);
    flag(panel,"setAllowsMultipleSelection:",0);
    flag(panel,"setCanCreateDirectories:",saving);
    if(saving){
        put(panel,"setPrompt:",str("Скачать"));
        put(panel,"setMessage:",str("Выберите папку для копии оригинала"));
    }else{
        put(panel,"setPrompt:",str("Открыть"));
        put(panel,"setMessage:",str("Выберите папку с фотографиями"));
    }
    if(value(panel,"runModal")!=1)return 0;
    return get(get(panel,"URL"),"path");
}
static B photoName(O name){
    return test(descriptionFilter,"evaluateWithObject:",name);
}
static B regular(O path){return equal(dict(attrs(path),NSFileType),NSFileTypeRegular);}
static void openAlbum(O block,O requested,O start){
    if(!count(requested)){error(block,"FOLDER");return;}
    O first=at(requested,0);
    O root=0;
    O files=list();
    O names=list();
    W i=0;
    if(count(requested)==1){
        O resolved=get(first,"stringByResolvingSymlinksInPath");
        if(equal(dict(attrs(resolved),NSFileType),NSFileTypeDirectory)){
            root=resolved;
        }else{
            if(!regular(first)||!photoName(nameOf(first))){error(block,"FILE");return;}
            root=get(resolved,"stringByDeletingLastPathComponent");
            start=nameOf(resolved);
        }
        O entries=two(fm,"contentsOfDirectoryAtPath:error:",root,0);
        if(!entries){error(block,"FOLDER");return;}
        while(i<count(entries)){
            O filename=at(entries,i);
            if(photoName(filename)){
                O p=one(root,"stringByAppendingPathComponent:",filename);
                if(regular(p)){add(files,p);add(names,filename);}
            }
            i=i+1;
        }
    }else{
        while(i<count(requested)){
            O p2=at(requested,i);
            if(photoName(nameOf(p2))&&regular(p2)&&!test(files,"containsObject:",p2)){
                add(files,p2);add(names,nameOf(p2));
            }
            i=i+1;
        }
    }
    if(!count(files)){error(block,"EMPTY");return;}
    replace(&paths,files);
    replace(&folder,root);
    replace(&shownPath,0);
    replace(&shownStamp,0);
    album=album+1;
    remaining=count(files);
    O pack=list();
    if(root){
        store(root,"LastDirectory");
        put(defaults,"removeObjectForKey:",str("LastName"));
        add(pack,nameOf(root));
    }else add(pack,str("Выбранные снимки"));
    add(pack,names);
    if(start)add(pack,start);else add(pack,str(""));
    add(pack,number(album));
    add(pack,boolean(root!=0));
    reply(block,pack,0);
}
static O preview(O path,W limit){
    O source=CGImageSourceCreateWithURL(url(path),0);
    if(!source)return 0;
    O options=get(cls("NSMutableDictionary"),"dictionary");
    put2(options,"setObject:forKey:",boolean(1),kCGImageSourceCreateThumbnailFromImageAlways);
    put2(options,"setObject:forKey:",boolean(1),kCGImageSourceCreateThumbnailWithTransform);
    put2(options,"setObject:forKey:",number(limit),kCGImageSourceThumbnailMaxPixelSize);
    O cg=CGImageSourceCreateThumbnailAtIndex(source,0,options);
    CFRelease(source);
    if(!cg)return 0;
    O rep=autoObj(one(alloc(cls("NSBitmapImageRep")),"initWithCGImage:",cg));
    CGImageRelease(cg);
    return msg(O,W,O)(rep,sel("representationUsingType:properties:"),4,get(cls("NSDictionary"),"dictionary"));
}
static void readPhoto(O block,O path,W limit){
    O info=attrs(path);
    if(!equal(dict(info,NSFileType),NSFileTypeRegular)){error(block,"FILE");return;}
    O data=0;
    if(limit==220||limit==8192)data=preview(path,limit);
    else if(limit==0)data=one(cls("NSData"),"dataWithContentsOfFile:",path);
    if(!data){error(block,"FILE");return;}
    if(limit!=220){
        replace(&shownPath,path);
        replace(&shownStamp,info);
    }
    reply(block,byNumber(data,"base64EncodedStringWithOptions:",0),0);
}
// Check what was displayed again after any modal window. Never follow a replaced link.
static B unchanged(O path){
    if(!equal(path,shownPath)||!shownStamp)return 0;
    O now=attrs(path);
    return equal(dict(now,NSFileType),NSFileTypeRegular)
        && equal(dict(now,NSFileSystemNumber),dict(shownStamp,NSFileSystemNumber))
        && equal(dict(now,NSFileSystemFileNumber),dict(shownStamp,NSFileSystemFileNumber))
        && equal(dict(now,NSFileSize),dict(shownStamp,NSFileSize))
        && equal(dict(now,NSFileModificationDate),dict(shownStamp,NSFileModificationDate));
}
static B question(O heading,O detail,Text proceed){
    O alert=autoObj(get(alloc(cls("NSAlert")),"init"));
    put(alert,"setMessageText:",heading);
    put(alert,"setInformativeText:",detail);
    O back=one(alert,"addButtonWithTitle:",str("Отмена"));
    O next=one(alert,"addButtonWithTitle:",str(proceed));
    put(next,"setKeyEquivalent:",str(""));
    put(back,"setKeyEquivalent:",str("\033"));
    return value(alert,"runModal")==1001;
}
static void download(O block,O path){
    O name=nameOf(path);
    while(1){
        O dir=pickDirectory(1);
        if(!dir){cancel(block);return;}
        if(!unchanged(path)){error(block,"CHANGED");return;}
        O dest=one(dir,"stringByAppendingPathComponent:",name);
        if(!attrs(dest)){
            if(act(fm,"copyItemAtURL:toURL:error:",url(path),url(dest),0)){
                reply(block,str("copied"),0);return;
            }
            if(!attrs(dest)){error(block,"COPY");return;}
        }
        if(!question(str("Файл с таким именем уже есть"),concat(name,str("\nВыберите другую папку, чтобы сохранить оба файла.")),"Другая папка")){
            cancel(block);return;
        }
    }
}
static void trash(O block,O path,W index){
    if(!question(str("Переместить оригинал в Корзину?"),path,"В корзину")){
        cancel(block);return;
    }
    if(!unchanged(path)){error(block,"CHANGED");return;}
    if(!act(fm,"trashItemAtURL:resultingItemURL:error:",url(path),0,0)){
        error(block,"TRASH");return;
    }
    msg(void,W,O)(paths,sel("replaceObjectAtIndex:withObject:"),index,get(cls("NSNull"),"null"));
    replace(&shownPath,0);replace(&shownStamp,0);
    remaining=remaining-1;
    if(folder){
        put(defaults,"removeObjectForKey:",str("LastName"));
        if(!remaining)forget();
    }
    reply(block,str("trashed"),0);
}
static void dispatch(O args,O block){
    if(!kind(args,"NSArray")||!count(args)||!kind(at(args,0),"NSString")){
        error(block,"REQUEST");return;
    }
    O cmd=at(args,0);
    if(is(cmd,"ready")){
        ready=1;
        O last=nameOf(setting("LastDirectory"));
        if(last)reply(block,last,0);else cancel(block);
        return;
    }
    if(is(cmd,"forget")){forget();cancel(block);return;}
    if(is(cmd,"screen")){put(window,"toggleFullScreen:",0);cancel(block);return;}
    if(is(cmd,"pending")){
        if(!pendingPaths){cancel(block);return;}
        O batch=autoObj(get(pendingPaths,"retain"));
        replace(&pendingPaths,0);
        openAlbum(block,batch,0);return;
    }
    if(is(cmd,"resume")||is(cmd,"folder")){
        O p=0;
        O start=0;
        if(is(cmd,"folder"))p=pickDirectory(0);
        else{
            p=setting("LastDirectory");start=setting("LastName");
            if(!p||!equal(dict(attrs(p),NSFileType),NSFileTypeDirectory)){error(block,"FOLDER");return;}
        }
        if(!p){cancel(block);return;}
        openAlbum(block,one(cls("NSArray"),"arrayWithObject:",p),start);return;
    }
    if(count(args)<3||!kind(at(args,1),"NSNumber")||!kind(at(args,2),"NSNumber")){
        error(block,"REQUEST");return;
    }
    W index=value(at(args,2),"unsignedIntegerValue");
    if(value(at(args,1),"unsignedIntegerValue")!=album||index>=count(paths)){
        error(block,"CHANGED");return;
    }
    O path=at(paths,index);
    if(!kind(path,"NSString")){error(block,"CHANGED");return;}
    if(is(cmd,"save")){
        if(folder)store(nameOf(path),"LastName");
        cancel(block);return;
    }
    if(is(cmd,"read")&&count(args)==4&&kind(at(args,3),"NSNumber")){
        readPhoto(block,path,value(at(args,3),"unsignedIntegerValue"));return;
    }
    if(!unchanged(path)){error(block,"CHANGED");return;}
    if(is(cmd,"download")){download(block,path);return;}
    if(is(cmd,"trash")){trash(block,path,index);return;}
    error(block,"REQUEST");
}
static void receive(O self,O selector,O controller,O message,O block){
    if(locked||get(message,"webView")!=view||!yes(get(message,"frameInfo"),"isMainFrame")){
        error(block,"REQUEST");return;
    }
    locked=1;
    O pool=get(alloc(cls("NSAutoreleasePool")),"init");
    dispatch(get(message,"body"),block);
    run(pool,"drain");
    locked=0;
}
static void queueOpen(O items){
    replace(&pendingPaths,items);
    put(window,"makeKeyAndOrderFront:",0);
    flag(app,"activateIgnoringOtherApps:",1);
    if(ready)evalJS("window.kadrOpenPending()");
}
static B openFile(O self,O selector,O sender,O filename){
    if(!filename)return 0;
    queueOpen(one(cls("NSArray"),"arrayWithObject:",filename));
    return 1;
}
static void openFiles(O self,O selector,O sender,O filenames){
    queueOpen(filenames);setNum(sender,"replyToOpenOrPrint:",0);
}
static O dropped(O info){
    O board=get(info,"draggingPasteboard");
    O types=one(cls("NSArray"),"arrayWithObject:",cls("NSURL"));
    O items=two(board,"readObjectsForClasses:options:",types,get(cls("NSDictionary"),"dictionary"));
    O accepted=list();
    W i=0;
    while(i<count(items)){
        O item=at(items,i);
        if(yes(item,"isFileURL")&&get(item,"path"))add(accepted,get(item,"path"));
        i=i+1;
    }
    return accepted;
}
static W enterDrag(O self,O selector,O info){
    if(locked||!count(dropped(info)))return 0;
    evalJS("window.kadrDrag(true)");return 1;
}
static W updateDrag(O self,O selector,O info){return !locked;}
static void endDrag(O self,O selector,O info){evalJS("window.kadrDrag(false)");}
static B prepareDrop(O self,O selector,O info){return !locked&&count(dropped(info))>0;}
static B performDrop(O self,O selector,O info){
    endDrag(self,selector,info);
    O items=dropped(info);
    if(locked||!count(items))return 0;
    queueOpen(items);return 1;
}
static void choose(O s,O k,O x){evalJS("window.kadrPick()");}
static void shuffle(O s,O k,O x){evalJS("window.kadrShuffle()");}
static void less(O s,O k,O x){evalJS("window.kadrNext(-1)");}
static void more(O s,O k,O x){evalJS("window.kadrNext(1)");}
static void strip(O s,O k,O x){evalJS("window.kadrStrip()");}
static void help(O s,O k,O x){evalJS("window.kadrHelp()");}
static void full(O s,O k,O x){evalJS("window.kadrScreen(true)");}
static void exitFull(O s,O k,O x){evalJS("window.kadrScreen(false)");}
static B quitOnClose(O s,O k,O x){return 1;}
static O menu(O parent,Text title){
    O item=autoObj(get(alloc(cls("NSMenuItem")),"init"));
    O m=autoObj(one(alloc(cls("NSMenu")),"initWithTitle:",str(title)));
    put(parent,"addItem:",item);
    put(item,"setSubmenu:",m);
    return m;
}
static void menuItem(O menu,Text name,Text action,Text key,O target){
    O x=three(menu,"addItemWithTitle:action:keyEquivalent:",str(name),sel(action),str(key));
    put(x,"setTarget:",target);
}
static void menus(void){
    O head=autoObj(get(alloc(cls("NSMenu")),"init"));
    O root=menu(head,"Кадр");
    menuItem(root,"О программе «Кадр»","orderFrontStandardAboutPanel:","",app);
    put(root,"addItem:",get(cls("NSMenuItem"),"separatorItem"));
    menuItem(root,"Скрыть «Кадр»","hide:","h",app);
    menuItem(root,"Завершить «Кадр»","terminate:","q",app);
    O file=menu(head,"Файл");
    menuItem(file,"Открыть папку…","choose:","o",delegate);
    menuItem(file,"Закрыть окно","performClose:","w",window);
    O show=menu(head,"Вид");
    menuItem(show,"Предыдущая фотография","less:","",delegate);
    menuItem(show,"Следующая фотография","more:","",delegate);
    menuItem(show,"Сменить порядок","mix:","",delegate);
    menuItem(show,"Миниатюры","strip:","",delegate);
    menuItem(show,"На весь экран","toggleFullScreen:","",window);
    O win=menu(head,"Окно");
    menuItem(win,"Свернуть","performMiniaturize:","m",window);
    menuItem(win,"Масштаб","performZoom:","",window);
    put(app,"setWindowsMenu:",win);
    menuItem(menu(head,"Справка"),"Управление","help:","",delegate);
    put(app,"setMainMenu:",head);
}
static void launch(O self,O selector,O note){
    put(window,"makeKeyAndOrderFront:",0);
    put(window,"makeFirstResponder:",view);
    flag(app,"activateIgnoringOtherApps:",1);
}
static O delegateClass(void){
    O c=objc_allocateClassPair(cls("NSObject"),"KadrWindowController",0);
    class_addProtocol(c,objc_getProtocol("NSApplicationDelegate"));
    class_addProtocol(c,objc_getProtocol("NSWindowDelegate"));
    class_addProtocol(c,objc_getProtocol("WKScriptMessageHandlerWithReply"));
    method(c,"applicationDidFinishLaunching:",launch,"v@:@");
    method(c,"applicationShouldTerminateAfterLastWindowClosed:",quitOnClose,"c@:@");
    method(c,"application:openFile:",openFile,"c@:@@");
    method(c,"application:openFiles:",openFiles,"v@:@@");
    method(c,"userContentController:didReceiveScriptMessage:replyHandler:",receive,"v@:@@@?");
    method(c,"windowDidEnterFullScreen:",full,"v@:@");
    method(c,"windowDidExitFullScreen:",exitFull,"v@:@");
    method(c,"choose:",choose,"v@:@");
    method(c,"mix:",shuffle,"v@:@");
    method(c,"less:",less,"v@:@");
    method(c,"more:",more,"v@:@");
    method(c,"strip:",strip,"v@:@");
    method(c,"help:",help,"v@:@");
    objc_registerClassPair(c);
    return c;
}
static O viewerClass(void){
    O c=objc_allocateClassPair(cls("WKWebView"),"KadrViewer",0);
    method(c,"draggingEntered:",enterDrag,"Q@:@");
    method(c,"draggingUpdated:",updateDrag,"Q@:@");
    method(c,"draggingExited:",endDrag,"v@:@");
    method(c,"prepareForDragOperation:",prepareDrop,"c@:@");
    method(c,"performDragOperation:",performDrop,"c@:@");
    method(c,"concludeDragOperation:",endDrag,"v@:@");
    objc_registerClassPair(c);
    return c;
}
int main(void){
    O pool=get(alloc(cls("NSAutoreleasePool")),"init");
    app=get(cls("NSApplication"),"sharedApplication");
    msg(B,W)(app,sel("setActivationPolicy:"),0);
    fm=get(cls("NSFileManager"),"defaultManager");
    defaults=get(cls("NSUserDefaults"),"standardUserDefaults");
    O regex=str("[^.].*[.](jpg|jpe|jpeg|jfif|png|apng|heic|heif|avif|gif|bmp|tif|tiff|webp|jxl)");
    descriptionFilter=get(two(cls("NSPredicate"),"predicateWithFormat:argumentArray:",str("SELF MATCHES[c] %@"),one(cls("NSArray"),"arrayWithObject:",regex)),"retain");
    delegate=get(alloc(delegateClass()),"init");
    put(app,"setDelegate:",delegate);
    window=makeWindow(alloc(cls("NSWindow")));
    put(window,"setTitle:",str("Кадр"));
    put(window,"setDelegate:",delegate);
    flag(window,"setReleasedWhenClosed:",0);
    minSize(window);
    setNum(window,"setCollectionBehavior:",128);
    run(window,"center");
    test(window,"setFrameAutosaveName:",str("KadrMainWindow"));
    put(window,"setAppearance:",one(cls("NSAppearance"),"appearanceNamed:",str("NSAppearanceNameDarkAqua")));
    O config=autoObj(get(alloc(cls("WKWebViewConfiguration")),"init"));
    put(config,"setWebsiteDataStore:",get(cls("WKWebsiteDataStore"),"nonPersistentDataStore"));
    put3(get(config,"userContentController"),"addScriptMessageHandlerWithReply:contentWorld:name:",delegate,get(cls("WKContentWorld"),"pageWorld"),str("kadr"));
    view=makeView(alloc(viewerClass()),config);
    put(window,"setContentView:",view);
    setNum(view,"setAutoresizingMask:",18);
    put(view,"registerForDraggedTypes:",one(cls("NSArray"),"arrayWithObject:",str("public.file-url")));
    menus();
    O page=two(get(cls("NSBundle"),"mainBundle"),"pathForResource:ofType:",str("Kadr"),str("html"));
    O html=msg(O,O,W,O)(cls("NSString"),sel("stringWithContentsOfFile:encoding:error:"),page,4,0);
    if(!html||!view||!delegate||!window)return 1;
    two(view,"loadHTMLString:baseURL:",html,0);
    run(app,"run");
    run(pool,"drain");
    return 0;
}
