// GlassLab only. No user pages, URLs or memory dumps. On a fatal error,
 // report the module-relative instruction offsets of the current thread.
namespace {
wchar_t errorFile[1024]{};
const char* testPhaseName="initializing";
LONG WINAPI traceError(EXCEPTION_POINTERS* error){
    HANDLE file=CreateFileW(errorFile,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                          nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return EXCEPTION_CONTINUE_SEARCH;
    char line[1024];DWORD wrote;
    auto put=[&](int size){
        if(size>0)WriteFile(file,line,(DWORD)size,&wrote,nullptr);
    };
    put(sprintf_s(line,"fault %08lx during %s\n",error->ExceptionRecord->ExceptionCode,testPhaseName));
    CONTEXT c=*error->ContextRecord;
    for(int i=0;i<30 && c.Rip;++i){
        DWORD64 base{};
        auto fn=RtlLookupFunctionEntry(c.Rip,&base,nullptr);
        MEMORY_BASIC_INFORMATION memory{};
        if(!VirtualQuery((void*)c.Rip,&memory,sizeof(memory)))break;
        wchar_t name[MAX_PATH]{};
        if(!GetModuleFileNameW((HMODULE)memory.AllocationBase,name,MAX_PATH))break;
        const wchar_t* last=wcsrchr(name,L'\\');
        put(sprintf_s(line,"%ls + %llx\n",last?last+1:name,c.Rip-(DWORD64)memory.AllocationBase));
        if(fn){
            void* data{};DWORD64 frame{};
            RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,c.Rip,fn,&c,&data,&frame,nullptr);
        }else if(c.Rsp && c.Rsp<(DWORD64)reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase){
            c.Rip=*reinterpret_cast<DWORD64*>(c.Rsp);c.Rsp+=8;
        }else break;
    }
    CloseHandle(file);
    return EXCEPTION_EXECUTE_HANDLER;
}
}
