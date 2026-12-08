#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int inject(HANDLE proc,const char*dllpath){
    size_t n=strlen(dllpath)+1;
    LPVOID rem=VirtualAllocEx(proc,NULL,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!rem){printf("VirtualAllocEx fail %lu\n",GetLastError());return 0;}
    if(!WriteProcessMemory(proc,rem,dllpath,n,NULL)){printf("WPM fail %lu\n",GetLastError());return 0;}
    HMODULE k=GetModuleHandleA("kernel32.dll");
    FARPROC ll=GetProcAddress(k,"LoadLibraryA");
    HANDLE th=CreateRemoteThread(proc,NULL,0,(LPTHREAD_START_ROUTINE)ll,rem,0,NULL);
    if(!th){printf("CreateRemoteThread fail %lu\n",GetLastError());return 0;}
    WaitForSingleObject(th,15000);
    DWORD code=0;GetExitCodeThread(th,&code);
    CloseHandle(th);VirtualFreeEx(proc,rem,0,MEM_RELEASE);
    printf("injected %s -> module=0x%lX\n",dllpath,code);
    return code!=0;
}

int main(int argc,char**argv){
    if(argc<4){printf("usage: injector <exe> <workdir> <dll1> [dll2 ...]\n");return 1;}
    const char*exe=argv[1];const char*wd=argv[2];
    STARTUPINFOA si;PROCESS_INFORMATION pi;
    ZeroMemory(&si,sizeof(si));si.cb=sizeof(si);ZeroMemory(&pi,sizeof(pi));
    char cmd[1024];snprintf(cmd,sizeof(cmd),"\"%s\"",exe);
    if(!CreateProcessA(exe,cmd,NULL,NULL,FALSE,0,NULL,wd,&si,&pi)){
        printf("CreateProcess fail %lu\n",GetLastError());return 1;
    }
    printf("started pid=%lu, waiting 1s for init...\n",pi.dwProcessId);
    Sleep(1000);
    for(int i=3;i<argc;i++){
        inject(pi.hProcess,argv[i]);
        Sleep(12000);
    }
    const char*ew=getenv("ETN_WAIT");
    if(ew && (strcmp(ew,"persist")==0 || atoi(ew)==0)){
        printf("persistent mode: injected, waiting for server to exit...\n");
        WaitForSingleObject(pi.hProcess,INFINITE);
        printf("server exited\n");
    } else {
        int finalWait=ew?atoi(ew):10;
        printf("waiting %ds for output...\n",finalWait);Sleep(finalWait*1000);
        TerminateProcess(pi.hProcess,0);
    }
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    printf("done\n");
    return 0;
}