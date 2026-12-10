// SPDX-License-Identifier: GPL-3.0-or-later
// Built as a separate binary in the pinned Skell Studio os-native-probe package.
// Uses the existing public-SDK host (ItsAlphaNeon / Lemon Studio); no vendor DLL
// or data is distributed. Load only a selected installed x64 effect.
#![cfg(windows)]
use std::{path::PathBuf, ptr, sync::atomic::{AtomicU32,Ordering::*}};
use os_native::Plugin;
use windows_sys::Win32::{
    Foundation::{CloseHandle, HANDLE, HWND, LPARAM,LRESULT,WPARAM,WAIT_TIMEOUT},
    System::{Memory::{OpenFileMappingW,MapViewOfFile,UnmapViewOfFile,FILE_MAP_ALL_ACCESS,MEMORY_MAPPED_VIEW_ADDRESS},
             Threading::{OpenProcess,OpenEventW,SetEvent,WaitForSingleObject,EVENT_MODIFY_STATE},
             LibraryLoader::GetModuleHandleW},
    UI::WindowsAndMessaging::*,
};
const Q:usize=512;const SLOTS:usize=4;
const STATE_BYTES:usize=2*1024*1024;
#[repr(C)] struct Slot{state:AtomicU32,sequence:u32,input:[f32;Q*2],output:[f32;Q*2]}
#[repr(C)] struct Shared{magic:u32,version:u32,rate:u32,parent:u32,status:AtomicU32,latency:AtomicU32,quit:AtomicU32,editor:AtomicU32,heartbeat:AtomicU32,tempo_milli:AtomicU32,playing:AtomicU32,slots:[Slot;SLOTS],state_command:AtomicU32,state_size:u32,state_data:[u8;STATE_BYTES],sdk_version:AtomicU32,block_frames:u32}
const _:()=assert!(std::mem::size_of::<Slot>()==8200&&std::mem::size_of::<Shared>()==2130012);
unsafe fn failure(s:*mut Shared,message:&str){unsafe{
    let bytes=message.as_bytes();let n=bytes.len().min(508);
    let target=ptr::addr_of_mut!((*s).state_data).cast::<u8>();
    ptr::copy_nonoverlapping(b"ERR!".as_ptr(),target,4);ptr::copy_nonoverlapping(bytes.as_ptr(),target.add(4),n);
    (*s).state_size=(n+4) as u32;(*s).state_command.store(7,Release);
}}
static PROGRAM_PATH:std::sync::OnceLock<std::ffi::CString>=std::sync::OnceLock::new();
static DIAGNOSTIC:std::sync::OnceLock<bool>=std::sync::OnceLock::new();
static HOST_TRACE:std::sync::Mutex<Vec<String>>=std::sync::Mutex::new(Vec::new());
static EFFECT_FOLDER:std::sync::OnceLock<PathBuf>=std::sync::OnceLock::new();
static RESOLVED_PATHS:std::sync::Mutex<std::collections::BTreeMap<String,std::ffi::CString>>=std::sync::Mutex::new(std::collections::BTreeMap::new());
fn resolve_data_path(selected:&std::path::Path,relative:&str,mode:isize)->Option<String>{
    let input=PathBuf::from(relative);
    if input.is_absolute()||input.components().any(|p|matches!(p,std::path::Component::ParentDir|std::path::Component::Prefix(_)|std::path::Component::RootDir)){return None}
    let candidate=selected.parent()?.join(input);
    if !candidate.starts_with(selected){return None}
    let resolved=if mode==0{candidate.canonicalize().ok()?}else if mode==1||mode==2{
        let mut ancestor=candidate.as_path();while !ancestor.exists(){ancestor=ancestor.parent()?;}
        if !ancestor.canonicalize().ok()?.starts_with(selected){return None}candidate
    }else{return None};
    if !resolved.starts_with(selected){return None}
    let raw=resolved.to_string_lossy();let normal=if let Some(unc)=raw.strip_prefix(r"\\?\UNC\"){format!(r"\\{}",unc)}else{raw.strip_prefix(r"\\?\").unwrap_or(&raw).to_owned()};
    Some(if relative.ends_with(['\\','/']){format!("{}\\",normal.trim_end_matches(['\\','/']))}else{normal})
}
fn data_path(address:isize,mode:isize)->Option<isize>{unsafe{
    if address<65536{return None}
    let mut bytes=Vec::new();
    for offset in 0..4096usize{let mut byte=0u8;let mut size=0;
        if windows_sys::Win32::System::Diagnostics::Debug::ReadProcessMemory(windows_sys::Win32::System::Threading::GetCurrentProcess(),(address as usize+offset) as *const _,(&mut byte as *mut u8).cast(),1,&mut size)==0{return None}
        if byte==0{break}bytes.push(byte);
    }
    if bytes.len()==4096{return None}
    let relative=std::str::from_utf8(&bytes).ok()?;
    let path=resolve_data_path(EFFECT_FOLDER.get()?,relative,mode)?;
    let mut cache=RESOLVED_PATHS.lock().ok()?;
    if !cache.contains_key(&path){if cache.len()>=256{return None}cache.insert(path.clone(),std::ffi::CString::new(path.clone()).ok()?);}
    Some(cache.get(&path)?.as_ptr() as isize)
}}
// The installed x64 data-path service has six arguments: context, request,
// input UTF-8, mode, flags, and a caller-owned 1024-byte UTF-8 output buffer.
// Its return is a success flag, not a returned string or managed-string value.
unsafe extern "system" fn path_context(a:isize,b:isize,c:isize,d:isize,_flags:isize,output:isize)->isize{
    if b==1019{
        if output<65536{return 0}
        if let Some(path)=data_path(c,d){unsafe{
            let bytes=std::ffi::CStr::from_ptr(path as *const i8).to_bytes_with_nul();
            if bytes.len()>1024{return 0}
            let mut written=0;
            return (windows_sys::Win32::System::Diagnostics::Debug::WriteProcessMemory(
                windows_sys::Win32::System::Threading::GetCurrentProcess(),output as *mut _,
                bytes.as_ptr().cast(),bytes.len(),&mut written)!=0&&written==bytes.len()) as isize;
        }}
        return 0;
    }
    if *DIAGNOSTIC.get_or_init(||false){
        if let Ok(mut log)=HOST_TRACE.lock(){if log.len()<128{log.push(format!("context_slot=6 a={a} request={b}"));}}
    }
    os_native::stub::context_object()
}
fn traced_context()->isize{
    static TABLE:std::sync::OnceLock<usize>=std::sync::OnceLock::new();
    let table=*TABLE.get_or_init(||{
        let original=os_native::stub::context_object() as *const usize;
        let source=unsafe{*original as *const usize};
        let mut methods=unsafe{std::slice::from_raw_parts(source,256)}.to_vec();
        methods[6]=path_context as *const () as usize;
        Box::leak(methods.into_boxed_slice()).as_ptr() as usize
    });
    let object=os_native::stub::context_object();unsafe{*(object as *mut usize)=table;}object
}
fn trace_host(id:isize,index:isize,value:isize)->Option<isize>{
    if *DIAGNOSTIC.get_or_init(||std::env::var_os("SKELL_NATIVE_DIAGNOSTIC_LOG").is_some()){
        let read=|address:isize|->String{unsafe{
            if address<65536{return String::new()}
            let mut bytes=[0u8;256];let mut size=0;
            if windows_sys::Win32::System::Diagnostics::Debug::ReadProcessMemory(windows_sys::Win32::System::Threading::GetCurrentProcess(),address as *const _,bytes.as_mut_ptr().cast(),bytes.len(),&mut size)==0{return String::new()}
            let end=bytes[..size].iter().position(|b|*b==0).unwrap_or(size);String::from_utf8_lossy(&bytes[..end]).into_owned()
        }};
        let paths=if id==14||id==28{format!(" index_text={:?} value_text={:?}",read(index),read(value))}else{String::new()};
        if let Ok(mut log)=HOST_TRACE.lock(){if log.len()<128{log.push(format!("id={id} index={index} value={value}{paths}"));}}
    }
    if id==71{return Some(traced_context())}
    if id==29{if let Some(path)=PROGRAM_PATH.get(){return Some(path.as_ptr() as isize)}}
    None
}
fn write_host_trace(){if let Some(path)=std::env::var_os("SKELL_NATIVE_DIAGNOSTIC_LOG"){
    if let Ok(log)=HOST_TRACE.lock(){let mut text=log.join("\n");if let Ok(extra)=os_native::host::CALL_LOG.lock(){text.push_str(&format!("\nUnhandled: {extra:?}"));}let _=std::fs::write(path,text);}
}}
fn wide(s:&str)->Vec<u16>{s.encode_utf16().chain(Some(0)).collect()}
static OWNER_PID:AtomicU32=AtomicU32::new(0);
unsafe extern "system" fn proc(h:HWND,m:u32,w:WPARAM,l:LPARAM)->LRESULT{
    unsafe{
        if m==WM_CLOSE{ShowWindow(h,SW_HIDE);return 0}
        if m==WM_APP+1{
            let parent=w as HWND;
            if !parent.is_null(){let mut pid=0;GetWindowThreadProcessId(parent,&mut pid);if pid!=OWNER_PID.load(Acquire){return 0}}
            ShowWindow(h,SW_HIDE);
            let style=if parent.is_null(){WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN}else{WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS};
            SetWindowLongPtrW(h,GWL_STYLE,style as isize);SetParent(h,parent);
            let vendor=GetWindow(h,GW_CHILD);let mut rect=std::mem::zeroed();
            if !vendor.is_null()&&GetWindowRect(vendor,&mut rect)!=0{
                rect.right-=rect.left;rect.bottom-=rect.top;rect.left=0;rect.top=0;
                if parent.is_null(){AdjustWindowRectEx(&mut rect,style,0,0);}
                SetWindowPos(h,ptr::null_mut(),0,0,rect.right-rect.left,rect.bottom-rect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
            }
            if !parent.is_null()||l!=0{ShowWindow(h,SW_SHOWNOACTIVATE);}return 1;
        }
        if m==WM_APP+2{
            let x=(w as u16) as i16 as i32;let y=((w>>16) as u16) as i16 as i32;
            SetWindowPos(h,ptr::null_mut(),x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);return 1;
        }
        if m==WM_APP+3{
            let vendor=GetWindow(h,GW_CHILD);let mut rect=std::mem::zeroed();
            if !vendor.is_null()&&GetWindowRect(vendor,&mut rect)!=0{
                SetWindowPos(h,ptr::null_mut(),0,0,rect.right-rect.left,rect.bottom-rect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
            return 1;
        }
        DefWindowProcW(h,m,w,l)
    }
}
unsafe fn editor_window(title:&str)->HWND{unsafe{
    let class=wide("SkellOriginalEffectTrial");let inst=GetModuleHandleW(ptr::null());
    let wc=WNDCLASSW{lpfnWndProc:Some(proc),hInstance:inst,lpszClassName:class.as_ptr(),..std::mem::zeroed()};
    RegisterClassW(&wc);
    CreateWindowExW(0,class.as_ptr(),wide(title).as_ptr(),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,900,500,ptr::null_mut(),ptr::null_mut(),inst,ptr::null())
}}
unsafe fn run(s:*mut Shared,selected:PathBuf,request:HANDLE,complete:HANDLE)->bool{unsafe{
    if (*s).magic!=0x534b464c||(*s).version!=6||!(8000..=192000).contains(&(*s).rate)||!(128..=Q as u32).contains(&(*s).block_frames){return false}
    let parent=OpenProcess(0x00100000,0,(*s).parent);
    if parent.is_null(){return false}
    OWNER_PID.store((*s).parent,Release);
    struct Handle(windows_sys::Win32::Foundation::HANDLE);
    impl Drop for Handle{fn drop(&mut self){unsafe{CloseHandle(self.0);}}}
    let _parent=Handle(parent);
    // Revalidate the selected path in the child; never accept a preset or
    // an arbitrary DLL. Match the Studio native catalog layout exactly.
    let Ok(dll)=selected.canonicalize() else{return false};
    let Some(folder)=dll.parent() else{return false};
    let Some(name)=folder.file_name() else{return false};
    let mut filename=name.to_os_string();filename.push("_x64.dll");
    if dll.file_name()!=Some(filename.as_os_str())||selected.file_name()!=dll.file_name()||
       selected.parent().and_then(|p|p.file_name())!=Some(name)||!dll.is_file(){return false}
    let Some(effects)=folder.parent() else{return false};
    let Some(fruity)=effects.parent() else{return false};
    let Some(plugins)=fruity.parent() else{return false};
    let Some(root)=plugins.parent() else{return false};
    if effects.file_name().and_then(|s|s.to_str())!=Some("Effects")||
       fruity.file_name().and_then(|s|s.to_str())!=Some("Fruity")||
       plugins.file_name().and_then(|s|s.to_str())!=Some("Plugins"){return false}
    // A canonical path is already resolved; reject redirected path shapes.
    let Ok(expected)=root.join("Plugins/Fruity/Effects").canonicalize() else{return false};
    if expected!=effects{return false}
    let title=format!("Original {} - Skell trial",name.to_string_lossy());
    let _=EFFECT_FOLDER.set(folder.to_path_buf());
    // Canonical Rust Windows paths use the extended \?\ syntax. The
    // public SDK's legacy ANSI GetProgPath service expects a normal DOS/UNC
    // directory, including its trailing separator. Keep DLL validation on
    // canonical paths; normalize only the string returned by that service.
    let raw=root.to_string_lossy();
    let normal=if let Some(unc)=raw.strip_prefix(r"\\?\UNC\"){format!(r"\\{}",unc)}
        else{raw.strip_prefix(r"\\?\").unwrap_or(&raw).to_owned()};
    let program=format!("{}\\",normal.trim_end_matches(['\\','/']));
    if let Ok(path)=std::ffi::CString::new(program){let _=PROGRAM_PATH.set(path);}
    os_native::host::set_dispatch_hook(Some(trace_host));
    let mut plugin=match Plugin::load(&dll,root,(*s).rate,Q){Ok(p)=>p,Err(e)=>{write_host_trace();failure(s,&e.to_string());return false}};
    if plugin.info.is_generator()||plugin.info.no_process(){failure(s,"Selected native plugin is a generator or does not process effect audio.");return false}
    let mut tempo=(*s).tempo_milli.load(Relaxed);let mut playing=(*s).playing.load(Relaxed)&1!=0;
    plugin.set_tempo(tempo.clamp(10000,999000) as f32/1000.,96);plugin.set_enabled(true);plugin.set_playing(playing);
    // Restore while unpublished, before measuring the plugin's resulting PDC.
    if (*s).state_command.load(Acquire)==4 {
        let n=(*s).state_size as usize;
        if n==0||n>STATE_BYTES{return false}
        (*s).state_command.store(5,Release);
        let data=std::slice::from_raw_parts(ptr::addr_of!((*s).state_data).cast::<u8>(),n);
        if !plugin.restore_state(data){failure(s,"Original SDK rejected or stopped while restoring its state.");return false}
        (*s).state_command.store(6,Release);
    }else{
        // Some effects' constructor defaults differ from the values their own
        // native state codec restores (observed in Reeverb 2). Start fresh
        // selections from that persisted representation too, so first playback,
        // project recall and export use the same parameter values.
        let data=match plugin.save_state(){Some(data) if !data.is_empty()&&data.len()<=STATE_BYTES=>data,_=>{failure(s,"Original default settings could not be captured.");return false}};
        if !plugin.restore_state(&data){failure(s,"Original default settings could not be initialized for reliable recall.");return false}
    }
    // Both fresh and restored effects start with the same reset DSP clock.
    // In particular Love Philter otherwise starts its envelope/pattern at a
    // different phase after state restore than after a fresh DLL load.
    plugin.set_tempo(tempo.clamp(10000,999000) as f32/1000.,96);
    plugin.set_enabled(true);plugin.dispatch(os_native::abi::dispatch::FLUSH,0,0);plugin.set_playing(playing);
    (*s).sdk_version.store(plugin.info.sdk_version as u32,Release);
    let latency=plugin.latency();if latency>64512||plugin.stopped().is_some(){return false}
    (*s).latency.store(latency,Release);(*s).status.store(1,Release);
    let slots=ptr::addr_of_mut!((*s).slots).cast::<Slot>();
    let mut window:HWND=ptr::null_mut();let mut inter=[0.0f32;Q*2];
    let frames=(*s).block_frames as usize;
    while (*s).quit.load(Acquire)==0{
        if WaitForSingleObject(parent,0)!=WAIT_TIMEOUT{std::process::exit(0)}
        if (*s).state_command.compare_exchange(1,2,AcqRel,Acquire).is_ok(){
            match plugin.save_state(){
                Some(data) if !data.is_empty()&&data.len()<=STATE_BYTES=>{
                    (*s).state_size=data.len() as u32;
                    ptr::copy_nonoverlapping(data.as_ptr(),ptr::addr_of_mut!((*s).state_data).cast::<u8>(),data.len());
                    (*s).state_command.store(3,Release);
                },
                _=>{(*s).state_command.store(7,Release);}
            }
        }
        let next_tempo=(*s).tempo_milli.load(Relaxed);let next_playing=(*s).playing.load(Relaxed)&1!=0;
        if next_tempo!=tempo{tempo=next_tempo;plugin.set_tempo(tempo.clamp(10000,999000) as f32/1000.,96);}
        if next_playing!=playing{playing=next_playing;plugin.set_playing(playing);}
        let editor_request=(*s).editor.swap(0,AcqRel);
        if editor_request!=0{
            if window.is_null(){
                window=editor_window(&title);if window.is_null(){return false}
                plugin.dispatch(0,0,window as isize);
                let ed=plugin.editor_handle() as HWND;
                if ed.is_null(){DestroyWindow(window);window=ptr::null_mut();continue}
                if !ed.is_null(){let mut rect=std::mem::zeroed();if GetWindowRect(ed,&mut rect)!=0{
                    SetWindowPos(window,ptr::null_mut(),0,0,(rect.right-rect.left+32).clamp(100,4096),(rect.bottom-rect.top+64).clamp(100,4096),SWP_NOMOVE|SWP_NOZORDER);
                }}
            }
            if editor_request==1{ShowWindow(window,SW_SHOW);}
        }
        for _ in 0..SLOTS{
            let mut found:*mut Slot=ptr::null_mut();
            for i in 0..SLOTS{let candidate=slots.add(i);
                if (*candidate).state.load(Acquire)!=1{continue}
                if found.is_null()||((*found).sequence!=(*candidate).sequence&&(*found).sequence.wrapping_sub((*candidate).sequence)<0x80000000){found=candidate}
            }
            if found.is_null(){break}
            (*found).state.store(2,Release);
            ptr::copy_nonoverlapping(ptr::addr_of!((*found).input).cast::<f32>(),inter.as_mut_ptr(),frames*2);
            if !plugin.eff_render(&mut inter[..frames*2])||plugin.latency()!=latency{failure(s,"Original SDK stopped while rendering, or changed its latency.");return false}
            ptr::copy_nonoverlapping(inter.as_ptr(),ptr::addr_of_mut!((*found).output).cast::<f32>(),frames*2);
            (*found).state.store(3,Release);
            SetEvent(complete);
        }
        let mut msg:MSG=std::mem::zeroed();
        while PeekMessageW(&mut msg,ptr::null_mut(),0,0,PM_REMOVE)!=0{TranslateMessage(&msg);DispatchMessageW(&msg);}
        plugin.idle();if plugin.stopped().is_some()||plugin.latency()!=latency{return false}
        (*s).heartbeat.fetch_add(1,Release);
        // Both live and offline submissions wake this loop immediately.
        // The timeout services the vendor GUI and heartbeat while audio is idle.
        WaitForSingleObject(request,1);
    }
    if !window.is_null(){plugin.dispatch(0,0,0);DestroyWindow(window);}
    drop(plugin);true
}}
#[cfg(test)] mod tests{
    use super::*;
    #[test] fn installed_data_path_service(){
        let root=std::env::temp_dir().join(format!("skell-path-test-{}",std::process::id()));
        let selected=root.join("Effect é");std::fs::create_dir_all(selected.join("Data")).unwrap();
        std::fs::write(selected.join("Data/Default.dat"),b"fixture").unwrap();
        let selected=selected.canonicalize().unwrap();let _=EFFECT_FOLDER.set(selected.clone());
        assert!(resolve_data_path(&selected,"Effect é\\Data\\Default.dat",0).unwrap().ends_with("Data\\Default.dat"));
        assert!(resolve_data_path(&selected,"Effect é\\Data\\Missing\\",1).unwrap().ends_with("Missing\\"));
        assert!(resolve_data_path(&selected,"Effect é\\Data\\Missing.dat",0).is_none());
        for path in ["..\\escape", "Other\\Data", "C:\\escape", "\\\\server\\share", "Effect é\\..\\escape"]{assert!(resolve_data_path(&selected,path,1).is_none());}
        assert!(resolve_data_path(&selected,"Effect é\\Data",9).is_none());
        let input=std::ffi::CString::new("Effect é\\Data\\Default.dat").unwrap();
        let mut output=[0xa5u8;1026];
        assert_eq!(unsafe{path_context(0,1019,input.as_ptr() as isize,0,0,output.as_mut_ptr() as isize)},1);
        let text=std::ffi::CStr::from_bytes_until_nul(&output).unwrap().to_str().unwrap();
        assert!(text.ends_with("Effect é\\Data\\Default.dat"));assert_eq!(&output[1024..],&[0xa5,0xa5]);
        assert_eq!(unsafe{path_context(0,1019,0,0,0,output.as_mut_ptr() as isize)},0);
        assert_eq!(unsafe{path_context(0,1019,input.as_ptr() as isize,0,0,0)},0);
        std::fs::remove_dir_all(&root).unwrap();
    }
}
fn main(){
    let mut args=std::env::args_os().skip(1);let Some(key)=args.next()else{std::process::exit(2)};let Some(root)=args.next()else{std::process::exit(2)};
    let Some(key)=key.to_str()else{std::process::exit(2)};
    if args.next().is_some()||!key.starts_with("Local\\SkellTrial-"){std::process::exit(2)}
    unsafe{
        let handle=OpenFileMappingW(FILE_MAP_ALL_ACCESS,0,wide(key).as_ptr());
        if handle.is_null(){std::process::exit(2)}
        let view:MEMORY_MAPPED_VIEW_ADDRESS=MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,std::mem::size_of::<Shared>());
        if view.Value.is_null(){CloseHandle(handle);std::process::exit(2)}
        let s=view.Value.cast::<Shared>();
        let request=OpenEventW(0x00100000,0,wide(&format!("{key}-audio-ready")).as_ptr());
        let complete=OpenEventW(EVENT_MODIFY_STATE,0,wide(&format!("{key}-audio-done")).as_ptr());
        let ok=if request.is_null()||complete.is_null(){failure(s,"Matching offline audio signals are missing.");false}else{run(s,PathBuf::from(root),request,complete)};
        (*s).status.store(if ok{3}else{2},Release);
        if !request.is_null(){CloseHandle(request);}if !complete.is_null(){CloseHandle(complete);}
        UnmapViewOfFile(view);CloseHandle(handle);
        std::process::exit(if ok{0}else{3});
    }
}
