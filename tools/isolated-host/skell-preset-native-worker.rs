// SPDX-License-Identifier: GPL-3.0-or-later
// Built as a separate binary in the pinned Skell Studio os-native-probe package.
// Uses the existing public-SDK host (ItsAlphaNeon / Lemon Studio); no vendor DLL
// or data is distributed. Load only a selected installed x64 effect.
#![cfg(windows)]
use std::{path::PathBuf, ptr, sync::atomic::{AtomicU32,Ordering::*}, time::Duration};
use os_native::Plugin;
use windows_sys::Win32::{
    Foundation::{CloseHandle, HWND, LPARAM,LRESULT,WPARAM,WAIT_TIMEOUT},
    System::{Memory::{OpenFileMappingW,MapViewOfFile,UnmapViewOfFile,FILE_MAP_ALL_ACCESS,MEMORY_MAPPED_VIEW_ADDRESS},
             Threading::{OpenProcess,WaitForSingleObject},
             LibraryLoader::GetModuleHandleW},
    UI::WindowsAndMessaging::*,
};
const Q:usize=512;const SLOTS:usize=4;
#[repr(C)] struct Slot{state:AtomicU32,sequence:u32,input:[f32;Q*2],output:[f32;Q*2]}
#[repr(C)] struct Shared{magic:u32,version:u32,rate:u32,parent:u32,status:AtomicU32,latency:AtomicU32,quit:AtomicU32,editor:AtomicU32,heartbeat:AtomicU32,tempo_milli:AtomicU32,playing:AtomicU32,slots:[Slot;SLOTS],state_command:AtomicU32,state_size:u32,state_data:[u8;1048576],sdk_version:AtomicU32}
const _:()=assert!(std::mem::size_of::<Slot>()==8200&&std::mem::size_of::<Shared>()==1081432);
unsafe fn failure(s:*mut Shared,message:&str){unsafe{
    let bytes=message.as_bytes();let n=bytes.len().min(508);
    let target=ptr::addr_of_mut!((*s).state_data).cast::<u8>();
    ptr::copy_nonoverlapping(b"ERR!".as_ptr(),target,4);ptr::copy_nonoverlapping(bytes.as_ptr(),target.add(4),n);
    (*s).state_size=(n+4) as u32;(*s).state_command.store(7,Release);
}}
fn wide(s:&str)->Vec<u16>{s.encode_utf16().chain(Some(0)).collect()}
unsafe extern "system" fn proc(h:HWND,m:u32,w:WPARAM,l:LPARAM)->LRESULT{
    unsafe{if m==WM_CLOSE{ShowWindow(h,SW_HIDE);return 0}DefWindowProcW(h,m,w,l)}
}
unsafe fn editor_window(title:&str)->HWND{unsafe{
    let class=wide("SkellOriginalEffectTrial");let inst=GetModuleHandleW(ptr::null());
    let wc=WNDCLASSW{lpfnWndProc:Some(proc),hInstance:inst,lpszClassName:class.as_ptr(),..std::mem::zeroed()};
    RegisterClassW(&wc);
    CreateWindowExW(0,class.as_ptr(),wide(title).as_ptr(),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,900,500,ptr::null_mut(),ptr::null_mut(),inst,ptr::null())
}}
unsafe fn run(s:*mut Shared,selected:PathBuf)->bool{unsafe{
    if (*s).magic!=0x534b464c||(*s).version!=3||!(8000..=192000).contains(&(*s).rate){return false}
    let parent=OpenProcess(0x00100000,0,(*s).parent);
    if parent.is_null(){return false}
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
    let mut plugin=match Plugin::load(&dll,root,(*s).rate,Q){Ok(p)=>p,Err(e)=>{failure(s,&e.to_string());return false}};
    if plugin.info.is_generator()||plugin.info.no_process(){failure(s,"Selected native plugin is a generator or does not process effect audio.");return false}
    let mut tempo=(*s).tempo_milli.load(Relaxed);let mut playing=(*s).playing.load(Relaxed)!=0;
    plugin.set_tempo(tempo.clamp(10000,999000) as f32/1000.,96);plugin.set_enabled(true);plugin.set_playing(playing);
    // Restore while unpublished, before measuring the plugin's resulting PDC.
    if (*s).state_command.load(Acquire)==4 {
        let n=(*s).state_size as usize;
        if n==0||n>1048576{return false}
        (*s).state_command.store(5,Release);
        let data=std::slice::from_raw_parts(ptr::addr_of!((*s).state_data).cast::<u8>(),n);
        if !plugin.restore_state(data){failure(s,"Original SDK rejected or stopped while restoring its state.");return false}
        (*s).state_command.store(6,Release);
    }
    (*s).sdk_version.store(plugin.info.sdk_version as u32,Release);
    let latency=plugin.latency();if latency>64512||plugin.stopped().is_some(){return false}
    (*s).latency.store(latency,Release);(*s).status.store(1,Release);
    let slots=ptr::addr_of_mut!((*s).slots).cast::<Slot>();
    let mut window:HWND=ptr::null_mut();let mut inter=[0.0f32;Q*2];
    while (*s).quit.load(Acquire)==0{
        if WaitForSingleObject(parent,0)!=WAIT_TIMEOUT{std::process::exit(0)}
        if (*s).state_command.compare_exchange(1,2,AcqRel,Acquire).is_ok(){
            match plugin.save_state(){
                Some(data) if !data.is_empty()&&data.len()<=1048576=>{
                    (*s).state_size=data.len() as u32;
                    ptr::copy_nonoverlapping(data.as_ptr(),ptr::addr_of_mut!((*s).state_data).cast::<u8>(),data.len());
                    (*s).state_command.store(3,Release);
                },
                _=>{(*s).state_command.store(7,Release);}
            }
        }
        let next_tempo=(*s).tempo_milli.load(Relaxed);let next_playing=(*s).playing.load(Relaxed)!=0;
        if next_tempo!=tempo{tempo=next_tempo;plugin.set_tempo(tempo.clamp(10000,999000) as f32/1000.,96);}
        if next_playing!=playing{playing=next_playing;plugin.set_playing(playing);}
        if (*s).editor.swap(0,AcqRel)!=0{
            if window.is_null(){
                window=editor_window(&title);if window.is_null(){return false}
                plugin.dispatch(0,0,window as isize);
                let ed=plugin.editor_handle() as HWND;
                if ed.is_null(){DestroyWindow(window);window=ptr::null_mut();continue}
                if !ed.is_null(){let mut rect=std::mem::zeroed();if GetWindowRect(ed,&mut rect)!=0{
                    SetWindowPos(window,ptr::null_mut(),0,0,(rect.right-rect.left+32).clamp(100,4096),(rect.bottom-rect.top+64).clamp(100,4096),SWP_NOMOVE|SWP_NOZORDER);
                }}
            }
            ShowWindow(window,SW_SHOW);
        }
        for _ in 0..SLOTS{
            let mut found:*mut Slot=ptr::null_mut();
            for i in 0..SLOTS{let candidate=slots.add(i);
                if (*candidate).state.load(Acquire)!=1{continue}
                if found.is_null()||((*found).sequence!=(*candidate).sequence&&(*found).sequence.wrapping_sub((*candidate).sequence)<0x80000000){found=candidate}
            }
            if found.is_null(){break}
            (*found).state.store(2,Release);
            ptr::copy_nonoverlapping(ptr::addr_of!((*found).input).cast::<f32>(),inter.as_mut_ptr(),Q*2);
            if !plugin.eff_render(&mut inter)||plugin.latency()!=latency{failure(s,"Original SDK stopped while rendering, or changed its latency.");return false}
            ptr::copy_nonoverlapping(inter.as_ptr(),ptr::addr_of_mut!((*found).output).cast::<f32>(),Q*2);
            (*found).state.store(3,Release);
        }
        let mut msg:MSG=std::mem::zeroed();
        while PeekMessageW(&mut msg,ptr::null_mut(),0,0,PM_REMOVE)!=0{TranslateMessage(&msg);DispatchMessageW(&msg);}
        plugin.idle();if plugin.stopped().is_some()||plugin.latency()!=latency{return false}
        (*s).heartbeat.fetch_add(1,Release);
        std::thread::sleep(Duration::from_millis(1));
    }
    if !window.is_null(){plugin.dispatch(0,0,0);DestroyWindow(window);}
    drop(plugin);true
}}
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
        let ok=run(s,PathBuf::from(root));(*s).status.store(if ok{3}else{2},Release);
        UnmapViewOfFile(view);CloseHandle(handle);
        std::process::exit(if ok{0}else{3});
    }
}
