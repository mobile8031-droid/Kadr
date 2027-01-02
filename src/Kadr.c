// Кадр 2.5 — macOS 12+. Single window, WebKit events on the main thread.
#include "Mac.h"
static O app,window,view,delegate,defaults,fm,host,playerView,player,videoPath;
static O audioPlayer,audioPath,normalWindowFrame;
static W audioIndex,audioFinished;
static O paths,descriptionFilter,pendingPaths,folder,sessionName,shownPath,shownStamp;
static W album,remaining,ready,locked,videoIndex;
// Only the main thread owns pending operations and WebKit reply blocks.
static O trashJob,trashReply;
static O preloadStamps;
static W preloadBusy,preloadSerial;
static W quitPending;
static B english, soundOnStart;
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
static Text lang(Text ru,Text en){if(english)return en;return ru;}
static void menus(void);
static void applyAppearance(void){
    O theme=setting("KadrTheme");
    O appearance=0;
    if(is(theme,"light"))appearance=one(cls("NSAppearance"),"appearanceNamed:",str("NSAppearanceNameAqua"));
    else if(!is(theme,"system"))appearance=one(cls("NSAppearance"),"appearanceNamed:",str("NSAppearanceNameDarkAqua"));
    put(window,"setAppearance:",appearance);
}
static O preferences(void){
    O out=list();
    O theme=setting("KadrTheme");
    add(out,str(lang("ru","en")));
    if(is(theme,"light")||is(theme,"system"))add(out,theme);else add(out,str("dark"));
    if(is(setting("KadrConfirmTrash"),"no"))add(out,str("no"));else add(out,str("yes"));
    if(soundOnStart)add(out,str("no"));else add(out,str("yes"));
    return out;
}
// Viewing history is session-only. Remove the two obsolete keys from older releases.
static void clearLegacyHistory(void){
    put(defaults,"removeObjectForKey:",str("LastName"));
    put(defaults,"removeObjectForKey:",str("LastDirectory"));
}
static void forget(void){
    replace(&folder,0);
    replace(&sessionName,0);
}
static void error(O block,Text reason){reply(block,0,str(reason));}
static void cancel(O block){reply(block,get(cls("NSNull"),"null"),0);}
static O pickDirectory(B saving){
    O panel=get(cls("NSOpenPanel"),"openPanel");
    // Open the file chooser in the home folder, rather than the previous selection.
    put(panel,"setDirectoryURL:",get(fm,"homeDirectoryForCurrentUser"));
    flag(panel,"setCanChooseDirectories:",1);
    flag(panel,"setCanChooseFiles:",0);
    flag(panel,"setAllowsMultipleSelection:",0);
    flag(panel,"setCanCreateDirectories:",saving);
    if(saving){
        put(panel,"setPrompt:",str(lang("Скачать","Copy")));
        put(panel,"setMessage:",str(lang("Выберите папку для копии оригинала","Choose a folder for the original file copy")));
    }else{
        put(panel,"setPrompt:",str(lang("Открыть","Open")));
        put(panel,"setMessage:",str(lang("Выберите папку с фото, видео и аудио","Choose a folder with photos, videos and audio")));
    }
    if(value(panel,"runModal")!=1)return 0;
    return get(get(panel,"URL"),"path");
}
static B mediaName(O name){
    return test(descriptionFilter,"evaluateWithObject:",name);
}
static B videoName(O name){
    O suffix=get(get(name,"pathExtension"),"lowercaseString");
    return is(suffix,"mp4")||is(suffix,"mov")||is(suffix,"m4v")||is(suffix,"mpg")||is(suffix,"mpeg")||is(suffix,"3gp");
}
static B audioName(O name){
    O suffix=get(get(name,"pathExtension"),"lowercaseString");
    return is(suffix,"mp3")||is(suffix,"wav")||is(suffix,"m4a")||is(suffix,"flac")||is(suffix,"aac")||is(suffix,"aiff")||is(suffix,"aif");
}
static void stopAudio(void){
    if(!audioPlayer)return;
    put(audioPlayer,"setDelegate:",0);
    run(audioPlayer,"stop");
    replace(&audioPlayer,0);
    replace(&audioPath,0);
    audioFinished=0;
}
static void finishAudio(O self,O selector,O sender,B success){
    if(sender!=audioPlayer)return;
    if(success)audioFinished=1;else audioFinished=2;
}
static O audioState(void){
    O result=list();
    add(result,number(audioMilliseconds(audioPlayer,str("duration"))));
    add(result,number(audioMilliseconds(audioPlayer,str("currentTime"))));
    add(result,boolean(yes(audioPlayer,"isPlaying")));
    add(result,number(audioFinished));
    return result;
}
static void stopVideo(void){
    if(!player)return;
    put3(get(cls("NSNotificationCenter"),"defaultCenter"),"removeObserver:name:object:",delegate,AVPlayerItemDidPlayToEndTimeNotification,get(player,"currentItem"));
    run(player,"pause");
    put(playerView,"setPlayer:",0);
    flag(playerView,"setHidden:",1);
    replace(&player,0);
    replace(&videoPath,0);
    put(window,"makeFirstResponder:",view);
}
static void finishVideo(O self,O selector,O item){
    if(!player||!equal(item,get(player,"currentItem")))return;
    O js=concat(str("window.kadrVideoEnded("),get(number(album),"stringValue"));
    js=concat(js,str(","));
    js=concat(js,get(number(videoIndex),"stringValue"));
    js=concat(js,str(")"));
    put2(view,"evaluateJavaScript:completionHandler:",js,0);
}
static void videoEnded(O self,O selector,O note){
    // AVFoundation may post this notification on a playback thread.
    msg(void,O,O,B)(self,sel("performSelectorOnMainThread:withObject:waitUntilDone:"),sel("finishVideo:"),get(note,"object"),0);
}
static void openVideo(O block,O path,W index){
    stopVideo();
    O info=attrs(path);
    if(!equal(dict(info,NSFileType),NSFileTypeRegular)||!videoName(nameOf(path))||!playerView){error(block,"VIDEO");return;}
    O next=one(cls("AVPlayer"),"playerWithURL:",url(path));
    if(!next){error(block,"VIDEO");return;}
    flag(next,"setMuted:",!soundOnStart);
    replace(&player,next);
    replace(&videoPath,path);
    videoIndex=index;
    // The usual file-identity protection also applies to movies.
    replace(&shownPath,path);
    replace(&shownStamp,info);
    put(playerView,"setPlayer:",player);
    msg(void,O,O,O,O)(get(cls("NSNotificationCenter"),"defaultCenter"),sel("addObserver:selector:name:object:"),delegate,sel("videoEnded:"),AVPlayerItemDidPlayToEndTimeNotification,get(player,"currentItem"));
    run(player,"play");
    reply(block,boolean(1),0);
}
static void openAudio(O block,O path,W index){
    stopVideo();stopAudio();
    O info=attrs(path);
    if(!equal(dict(info,NSFileType),NSFileTypeRegular)||!audioName(nameOf(path))){error(block,"AUDIO");return;}
    O next=autoObj(two(alloc(cls("AVAudioPlayer")),"initWithContentsOfURL:error:",url(path),0));
    if(!next||!yes(next,"prepareToPlay")){error(block,"AUDIO");return;}
    replace(&audioPlayer,next);
    replace(&audioPath,path);
    audioIndex=index;audioFinished=0;
    put(audioPlayer,"setDelegate:",delegate);
    replace(&shownPath,path);replace(&shownStamp,info);
    reply(block,audioState(),0);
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
            if(!regular(first)||!mediaName(nameOf(first))){error(block,"FILE");return;}
            root=get(resolved,"stringByDeletingLastPathComponent");
            start=nameOf(resolved);
        }
        O entries=two(fm,"contentsOfDirectoryAtPath:error:",root,0);
        if(!entries){error(block,"FOLDER");return;}
        while(i<count(entries)){
            O filename=at(entries,i);
            if(mediaName(filename)){
                O p=one(root,"stringByAppendingPathComponent:",filename);
                if(regular(p)){add(files,p);add(names,filename);}
            }
            i=i+1;
        }
    }else{
        while(i<count(requested)){
            O p2=at(requested,i);
            if(mediaName(nameOf(p2))&&regular(p2)&&!test(files,"containsObject:",p2)){
                add(files,p2);add(names,nameOf(p2));
            }
            i=i+1;
        }
    }
    if(!count(files)){error(block,"EMPTY");return;}
    stopVideo();stopAudio();
    replace(&paths,files);
    replace(&folder,root);
    replace(&sessionName,0);
    replace(&shownPath,0);
    replace(&shownStamp,0);
    album=album+1;
    replace(&preloadStamps,0);
    remaining=count(files);
    O pack=list();
    if(root){
        add(pack,nameOf(root));
    }else add(pack,str(lang("Выбранные файлы","Selected files")));
    add(pack,names);
    if(start)add(pack,start);else add(pack,str(""));
    add(pack,number(album));
    add(pack,boolean(root!=0));
    // Keep dates aligned with native file IDs even when metadata is missing.
    O dates=list();
    O keys=one(cls("NSArray"),"arrayWithObject:",NSURLAddedToDirectoryDateKey);
    O formatter=autoObj(get(alloc(cls("NSISO8601DateFormatter")),"init"));
    setNum(formatter,"setFormatOptions:",3955); // Internet date/time with fractional seconds, UTC
    i=0;
    while(i<count(files)){
        O values=two(url(at(files,i)),"resourceValuesForKeys:error:",keys,0);
        O date=dict(values,NSURLAddedToDirectoryDateKey);
        if(kind(date,"NSDate"))add(dates,one(formatter,"stringFromDate:",date));
        else add(dates,str(""));
        i=i+1;
    }
    add(pack,dates);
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
    if(limit!=220){stopVideo();stopAudio();}
    O info=attrs(path);
    if(!equal(dict(info,NSFileType),NSFileTypeRegular)||videoName(nameOf(path))||audioName(nameOf(path))){error(block,"FILE");return;}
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
static B sameFile(O now,O stamp){
    return equal(dict(now,NSFileType),NSFileTypeRegular)
        && equal(dict(now,NSFileSystemNumber),dict(stamp,NSFileSystemNumber))
        && equal(dict(now,NSFileSystemFileNumber),dict(stamp,NSFileSystemFileNumber))
        && equal(dict(now,NSFileSize),dict(stamp,NSFileSize))
        && equal(dict(now,NSFileModificationDate),dict(stamp,NSFileModificationDate));
}
static B unchanged(O path){
    return equal(path,shownPath)&&shownStamp&&sameFile(attrs(path),shownStamp);
}
// A single background reader never touches the selected file or either player.
// Its receipt is bound to the exact file identity and album, not merely a name.
static B preloadSizeOK(O path){
    O source=CGImageSourceCreateWithURL(url(path),0);
    if(!source)return 0;
    O props=CGImageSourceCopyPropertiesAtIndex(source,0,0);
    W w=value(dict(props,kCGImagePropertyPixelWidth),"unsignedIntegerValue");
    W h=value(dict(props,kCGImagePropertyPixelHeight),"unsignedIntegerValue");
    if(props)CFRelease(props);
    CFRelease(source);
    // Reject oversized or unknown dimensions before reading/decoding in background.
    return w&&h&&w<8193&&h<8193&&w*h<28000001;
}
static void preloadPhoto(O self,O selector,O task){
    O pool=get(alloc(cls("NSAutoreleasePool")),"init");
    O manager=autoObj(get(alloc(cls("NSFileManager")),"init"));
    O path=at(task,0);
    O before=two(manager,"attributesOfItemAtPath:error:",path,0);
    O data=0;
    W limit=value(at(task,3),"unsignedIntegerValue");
    if(equal(dict(before,NSFileType),NSFileTypeRegular)&&value(dict(before,NSFileSize),"unsignedIntegerValue")<16777217&&preloadSizeOK(path)){
        if(limit==8192)data=preview(path,limit);
        else if(limit==0)data=one(cls("NSData"),"dataWithContentsOfFile:",path);
    }
    O result=list();
    add(result,task);
    O after=two(manager,"attributesOfItemAtPath:error:",path,0);
    if(data&&value(data,"length")<16777217&&sameFile(after,before)){
        add(result,before);
        add(result,byNumber(data,"base64EncodedStringWithOptions:",0));
    }
    msg(void,O,O,B)(self,sel("performSelectorOnMainThread:withObject:waitUntilDone:"),sel("finishPreload:"),result,0);
    run(pool,"drain");
}
static void finishPreload(O self,O selector,O result){
    preloadBusy=0;
    O task=at(result,0);
    O block=at(task,4);
    W index=value(at(task,2),"unsignedIntegerValue");
    O path=at(task,0);
    if(count(result)!=3||value(at(task,1),"unsignedIntegerValue")!=album||index>=count(paths)||!equal(at(paths,index),path)||!sameFile(attrs(path),at(result,1))){
        cancel(block);return;
    }
    if(!preloadStamps)replace(&preloadStamps,list());
    preloadSerial=preloadSerial+1;
    O stamp=list();
    add(stamp,path);add(stamp,at(result,1));add(stamp,number(preloadSerial));
    add(preloadStamps,stamp);
    while(count(preloadStamps)>4)setNum(preloadStamps,"removeObjectAtIndex:",0);
    O pack=list();
    add(pack,number(preloadSerial));add(pack,at(result,2));reply(block,pack,0);
}
static void startPreload(O block,O path,W index,W limit){
    if(preloadBusy||videoName(nameOf(path))||audioName(nameOf(path))||(limit!=0&&limit!=8192)){cancel(block);return;}
    preloadBusy=1;
    O task=list();
    add(task,path);add(task,number(album));add(task,number(index));add(task,number(limit));
    O copied=get(block,"copy");
    add(task,copied);run(copied,"release");
    put2(delegate,"performSelectorInBackground:withObject:",sel("preloadPhoto:"),task);
}
static void activatePreload(O block,O path,W token){
    W i=0;
    while(i<count(preloadStamps)){
        O stamp=at(preloadStamps,i);
        if(value(at(stamp,2),"unsignedIntegerValue")==token&&equal(at(stamp,0),path)){
            if(!sameFile(attrs(path),at(stamp,1))){error(block,"CHANGED");return;}
            stopVideo();stopAudio();
            replace(&shownPath,path);replace(&shownStamp,at(stamp,1));
            setNum(preloadStamps,"removeObjectAtIndex:",i);
            reply(block,boolean(1),0);return;
        }
        i=i+1;
    }
    error(block,"CHANGED");
}
static B question(O heading,O detail,Text proceed){
    O alert=autoObj(get(alloc(cls("NSAlert")),"init"));
    put(alert,"setMessageText:",heading);
    put(alert,"setInformativeText:",detail);
    O back=one(alert,"addButtonWithTitle:",str(lang("Отмена","Cancel")));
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
        if(!question(str(lang("Файл с таким именем уже есть","A file with this name already exists")),concat(name,str(lang("\nВыберите другую папку, чтобы сохранить оба файла.","\nChoose another folder to keep both files."))),lang("Другая папка","Another Folder"))){
            cancel(block);return;
        }
    }
}
static void trash(O block,O path,W index){
    if(trashJob){error(block,"BUSY");return;}
    if(!equal(path,shownPath)||!shownStamp){error(block,"CHANGED");return;}
    // Capture the displayed file before any read can change shownPath.
    O task=list();
    add(task,path);add(task,shownStamp);add(task,number(index));
    trashJob=get(task,"copy");
    trashReply=get(block,"copy");
    put2(delegate,"performSelectorInBackground:withObject:",sel("movePhoto:"),trashJob);
}
// No mutable album state or UI calls here. Verify the saved identity immediately
// before the one allowed filesystem operation, even if the next frame is visible.
static O moveOriginal(O manager,O path,O stamp){
    O components=get(get(path,"stringByResolvingSymlinksInPath"),"pathComponents");
    if(!components||test(components,"containsObject:",str(".Trash"))||test(components,"containsObject:",str(".Trashes"))){
        return str("ALREADY_TRASHED");
    }
    O now=two(manager,"attributesOfItemAtPath:error:",path,0);
    if(!sameFile(now,stamp))return str("CHANGED");
    if(!act(manager,"trashItemAtURL:resultingItemURL:error:",url(path),0,0))return str("TRASH");
    return str("trashed");
}
static void movePhoto(O self,O selector,O task){
    O pool=get(alloc(cls("NSAutoreleasePool")),"init");
    O manager=autoObj(get(alloc(cls("NSFileManager")),"init"));
    O result=moveOriginal(manager,at(task,0),at(task,1));
    msg(void,O,O,B)(self,sel("performSelectorOnMainThread:withObject:waitUntilDone:"),sel("finishMove:"),result,0);
    run(pool,"drain");
}
static void finishMove(O self,O selector,O result){
    if(!trashJob)return;
    O block=trashReply;
    if(is(result,"trashed")){
        W index=value(at(trashJob,2),"unsignedIntegerValue");
        msg(void,W,O)(paths,sel("replaceObjectAtIndex:withObject:"),index,get(cls("NSNull"),"null"));
        // A read of the next frame may already have completed.
        if(equal(shownPath,at(trashJob,0))){
            replace(&shownPath,0);replace(&shownStamp,0);
        }
        remaining=remaining-1;
        if(folder){
            replace(&sessionName,0);
            if(!remaining)forget();
        }
    }
    run(trashJob,"release");trashJob=0;trashReply=0;
    if(is(result,"trashed"))reply(block,result,0);
    else reply(block,0,result);
    run(block,"release");
    if(quitPending){
        quitPending=0;
        flag(app,"replyToApplicationShouldTerminate:",1);
    }
}
static W shouldQuit(O self,O selector,O sender){
    if(!trashJob)return 1;
    quitPending=1;return 2;
}
static void dispatch(O args,O block){
    if(!kind(args,"NSArray")||!count(args)||!kind(at(args,0),"NSString")){
        error(block,"REQUEST");return;
    }
    O cmd=at(args,0);
    // A pending move permits image reads but never a second action or a new album.
    if(trashJob&&!is(cmd,"read")&&!is(cmd,"activatePreload")&&!is(cmd,"screen")&&!is(cmd,"videoOpen")&&!is(cmd,"videoClose")&&!is(cmd,"videoLayout")&&!is(cmd,"videoStatus")&&!is(cmd,"audioOpen")&&!is(cmd,"audioClose")&&!is(cmd,"audioStatus")){error(block,"BUSY");return;}
    if(is(cmd,"ready")){
        ready=1;
        clearLegacyHistory();
        cancel(block);
        return;
    }

    if(is(cmd,"settingsGet")){reply(block,preferences(),0);return;}
    if(is(cmd,"settingsSet")){
        if(count(args)!=5||!kind(at(args,1),"NSString")||!kind(at(args,2),"NSString")||!kind(at(args,3),"NSString")||!kind(at(args,4),"NSString")){error(block,"REQUEST");return;}
        O language=at(args,1);O theme=at(args,2);O confirm=at(args,3);O muted=at(args,4);
        if((!is(language,"ru")&&!is(language,"en"))||(!is(theme,"light")&&!is(theme,"dark")&&!is(theme,"system"))||(!is(confirm,"yes")&&!is(confirm,"no"))||(!is(muted,"yes")&&!is(muted,"no"))){error(block,"REQUEST");return;}
        B changed=english!=is(language,"en");
        english=is(language,"en");soundOnStart=is(muted,"no");
        store(language,"KadrLanguage");store(theme,"KadrTheme");store(confirm,"KadrConfirmTrash");store(muted,"KadrMuted");
        applyAppearance();
        if(changed){put(window,"setTitle:",str(lang("Кадр 2.5 Sun","Kadr 2.5 Sun")));menus();}
        reply(block,preferences(),0);return;
    }
    if(is(cmd,"forget")){forget();cancel(block);return;}
    if(is(cmd,"compactOn")){if(!normalWindowFrame)replace(&normalWindowFrame,get(window,"stringWithSavedFrame"));audioWindow(window,1);cancel(block);return;}
    if(is(cmd,"compactOff")){audioWindow(window,0);if(normalWindowFrame){test(window,"setFrameFromString:",normalWindowFrame);replace(&normalWindowFrame,0);}cancel(block);return;}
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
            p=folder;
            start=autoObj(get(sessionName,"retain"));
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
        if(folder)replace(&sessionName,nameOf(path));
        cancel(block);return;
    }
    if(is(cmd,"preload")&&count(args)==4&&kind(at(args,3),"NSNumber")){
        startPreload(block,path,index,value(at(args,3),"unsignedIntegerValue"));return;
    }
    if(is(cmd,"activatePreload")&&count(args)==4&&kind(at(args,3),"NSNumber")){
        activatePreload(block,path,value(at(args,3),"unsignedIntegerValue"));return;
    }
    if(is(cmd,"read")&&count(args)==4&&kind(at(args,3),"NSNumber")){
        readPhoto(block,path,value(at(args,3),"unsignedIntegerValue"));return;
    }
    if(is(cmd,"videoOpen")){stopAudio();openVideo(block,path,index);return;}
    if(is(cmd,"videoClose")){if(player&&videoIndex==index&&equal(path,videoPath))stopVideo();cancel(block);return;}
    if(is(cmd,"videoLayout")||is(cmd,"videoStatus")||is(cmd,"videoToggle")||is(cmd,"videoHide")){
        if(!player||videoIndex!=index||!equal(path,videoPath)){error(block,"CHANGED");return;}
        if(is(cmd,"videoStatus")){reply(block,number(value(get(player,"currentItem"),"status")),0);return;}
        if(is(cmd,"videoToggle")){
            if(value(player,"timeControlStatus"))run(player,"pause");else run(player,"play");
            cancel(block);return;
        }
        if(is(cmd,"videoHide")){run(player,"pause");flag(playerView,"setHidden:",1);cancel(block);return;}
        if(count(args)!=7||!kind(at(args,3),"NSNumber")||!kind(at(args,4),"NSNumber")||!kind(at(args,5),"NSNumber")||!kind(at(args,6),"NSNumber")){error(block,"REQUEST");return;}
        W x=value(at(args,3),"unsignedIntegerValue");
        W y=value(at(args,4),"unsignedIntegerValue");
        W w=value(at(args,5),"unsignedIntegerValue");
        W h=value(at(args,6),"unsignedIntegerValue");
        if(x>20000||y>20000||w>20000||h>20000||!w||!h){error(block,"REQUEST");return;}
        layoutVideoView(playerView,x,y,w,h);
        flag(playerView,"setHidden:",0);cancel(block);return;
    }
    if(is(cmd,"audioOpen")){openAudio(block,path,index);return;}
    if(is(cmd,"audioClose")){
        if(audioPlayer&&audioIndex==index&&equal(path,audioPath))stopAudio();
        cancel(block);return;
    }
    if(is(cmd,"audioArtwork")){
        if(!audioPlayer||audioIndex!=index||!equal(path,audioPath)||!unchanged(path)){error(block,"CHANGED");return;}
        O asset=two(cls("AVURLAsset"),"URLAssetWithURL:options:",url(path),0);
        O metadata=get(asset,"commonMetadata");
        W i=0;
        while(i<count(metadata)){
            O item=at(metadata,i);
            if(is(get(item,"commonKey"),"artwork")){
                O data=get(item,"dataValue");
                if(data&&value(data,"length")<2097153){reply(block,byNumber(data,"base64EncodedStringWithOptions:",0),0);return;}
            }
            i=i+1;
        }
        cancel(block);return;
    }
    if(is(cmd,"audioStatus")||is(cmd,"audioToggle")||is(cmd,"audioSeek")||is(cmd,"audioVolume")){
        if(!audioPlayer||audioIndex!=index||!equal(path,audioPath)){error(block,"CHANGED");return;}
        if(is(cmd,"audioToggle")){
            if(yes(audioPlayer,"isPlaying"))run(audioPlayer,"pause");
            else{audioFinished=0;if(!yes(audioPlayer,"play")){error(block,"AUDIO");return;}}
        }
        if(is(cmd,"audioSeek")||is(cmd,"audioVolume")){
            if(count(args)!=4||!kind(at(args,3),"NSNumber")){error(block,"REQUEST");return;}
            W arg=value(at(args,3),"unsignedIntegerValue");
            if(is(cmd,"audioSeek")){
                if(arg>audioMilliseconds(audioPlayer,str("duration"))){error(block,"REQUEST");return;}
                audioSetTime(audioPlayer,arg);audioFinished=0;
            }else{
                if(arg>100){error(block,"REQUEST");return;}
                audioSetVolume(audioPlayer,arg);
            }
        }
        reply(block,audioState(),0);return;
    }
    if(is(cmd,"confirmTrash")){
        if(!unchanged(path)){error(block,"CHANGED");return;}
        if(is(setting("KadrConfirmTrash"),"no")){reply(block,boolean(1),0);return;}
        B accepted=question(str(lang("Переместить файл в Корзину?","Move file to Trash?")),nameOf(path),lang("В Корзину","Move to Trash"));
        reply(block,boolean(accepted),0);return;
    }
    if(is(cmd,"trash")){
        if(equal(path,videoPath)&&equal(path,shownPath)&&shownStamp)stopVideo();
        if(equal(path,audioPath)&&equal(path,shownPath)&&shownStamp)stopAudio();
        trash(block,path,index);return;
    }
    if(!unchanged(path)){error(block,"CHANGED");return;}
    if(is(cmd,"download")){download(block,path);return;}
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
static void settingsMenu(O s,O k,O x){evalJS("window.kadrSettings()");}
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
static void navMenuItem(O m,Text name,Text action,Text key){
    O item=three(m,"addItemWithTitle:action:keyEquivalent:",str(name),sel(action),str(key));
    put(item,"setTarget:",delegate);
    setNum(item,"setKeyEquivalentModifierMask:",0);
}
static void menus(void){
    O head=autoObj(get(alloc(cls("NSMenu")),"init"));
    O root=menu(head,lang("Кадр","Kadr"));
    menuItem(root,lang("О программе «Кадр»","About Kadr"),"orderFrontStandardAboutPanel:","",app);
    menuItem(root,lang("Настройки…","Settings…"),"settings:",",",delegate);
    put(root,"addItem:",get(cls("NSMenuItem"),"separatorItem"));
    menuItem(root,lang("Скрыть «Кадр»","Hide Kadr"),"hide:","h",app);
    menuItem(root,lang("Завершить «Кадр»","Quit Kadr"),"terminate:","q",app);
    O file=menu(head,lang("Файл","File"));
    menuItem(file,lang("Открыть папку…","Open Folder…"),"choose:","o",delegate);
    menuItem(file,lang("Закрыть окно","Close Window"),"performClose:","w",window);
    O show=menu(head,lang("Вид","View"));
    navMenuItem(show,lang("Предыдущий файл","Previous File"),"less:","");
    navMenuItem(show,lang("Следующий файл","Next File"),"more:","");
    menuItem(show,lang("Сменить порядок","Toggle Shuffle"),"mix:","",delegate);
    menuItem(show,lang("Миниатюры","Thumbnails"),"strip:","",delegate);
    menuItem(show,lang("На весь экран","Enter Full Screen"),"toggleFullScreen:","",window);
    O win=menu(head,lang("Окно","Window"));
    menuItem(win,lang("Свернуть","Minimize"),"performMiniaturize:","m",window);
    menuItem(win,lang("Масштаб","Zoom"),"performZoom:","",window);
    put(app,"setWindowsMenu:",win);
    menuItem(menu(head,lang("Справка","Help")),lang("Управление","Controls"),"help:","",delegate);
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
    method(c,"applicationShouldTerminate:",shouldQuit,"Q@:@");
    method(c,"movePhoto:",movePhoto,"v@:@");
    method(c,"preloadPhoto:",preloadPhoto,"v@:@");
    method(c,"finishPreload:",finishPreload,"v@:@");
    method(c,"finishMove:",finishMove,"v@:@");
    method(c,"audioPlayerDidFinishPlaying:successfully:",finishAudio,"v@:@c");
    method(c,"videoEnded:",videoEnded,"v@:@");
    method(c,"finishVideo:",finishVideo,"v@:@");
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
    method(c,"settings:",settingsMenu,"v@:@");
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
    clearLegacyHistory();
    english=is(setting("KadrLanguage"),"en");
    soundOnStart=is(setting("KadrMuted"),"no");
    O regex=str("[^.].*[.](jpg|jpe|jpeg|jfif|png|apng|heic|heif|avif|gif|bmp|tif|tiff|webp|jxl|mp4|mov|m4v|mpg|mpeg|3gp|mp3|wav|m4a|flac|aac|aiff|aif)");
    descriptionFilter=get(two(cls("NSPredicate"),"predicateWithFormat:argumentArray:",str("SELF MATCHES[c] %@"),one(cls("NSArray"),"arrayWithObject:",regex)),"retain");
    delegate=get(alloc(delegateClass()),"init");
    put(app,"setDelegate:",delegate);
    window=makeWindow(alloc(cls("NSWindow")));
    put(window,"setTitle:",str(lang("Кадр 2.5 Sun","Kadr 2.5 Sun")));
    put(window,"setDelegate:",delegate);
    flag(window,"setReleasedWhenClosed:",0);
    flag(window,"setRestorable:",0);
    minSize(window);
    setNum(window,"setCollectionBehavior:",128);
    run(window,"center");
    test(window,"setFrameAutosaveName:",str("KadrMainWindow"));
    applyAppearance();
    O config=autoObj(get(alloc(cls("WKWebViewConfiguration")),"init"));
    put(config,"setWebsiteDataStore:",get(cls("WKWebsiteDataStore"),"nonPersistentDataStore"));
    put3(get(config,"userContentController"),"addScriptMessageHandlerWithReply:contentWorld:name:",delegate,get(cls("WKContentWorld"),"pageWorld"),str("kadr"));
    view=makeView(alloc(viewerClass()),config);
    host=autoObj(get(alloc(cls("NSView")),"init"));
    put(window,"setContentView:",host);
    flag(view,"setTranslatesAutoresizingMaskIntoConstraints:",0);
    put(host,"addSubview:",view);
    flag(one(get(view,"leadingAnchor"),"constraintEqualToAnchor:",get(host,"leadingAnchor")),"setActive:",1);
    flag(one(get(view,"trailingAnchor"),"constraintEqualToAnchor:",get(host,"trailingAnchor")),"setActive:",1);
    flag(one(get(view,"topAnchor"),"constraintEqualToAnchor:",get(host,"topAnchor")),"setActive:",1);
    flag(one(get(view,"bottomAnchor"),"constraintEqualToAnchor:",get(host,"bottomAnchor")),"setActive:",1);
    playerView=autoObj(get(alloc(cls("AVPlayerView")),"init"));
    if(playerView){
        setNum(playerView,"setControlsStyle:",1);
        flag(playerView,"setHidden:",1);
        put(host,"addSubview:",playerView);
    }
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
