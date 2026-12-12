#pragma once
#include "Storyboard_Model.h"
#ifndef _WIN32
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace Storyboard {
// Nonblocking pipes keep the editor responsive while trusted gameplay executes.
struct Session {
    std::string token=ID(), pending, log;
    bool busy=false;
#ifdef _WIN32
    HANDLE process=nullptr, input=nullptr, output=nullptr, job=nullptr;
    static std::wstring Quote(const std::wstring &arg){
        std::wstring out=L"\"";int slashes=0;
        for(wchar_t c:arg){if(c==L'\\'){++slashes;continue;}if(c==L'"'){out.append(slashes*2+1,L'\\');out+=c;}else {out.append(slashes,L'\\');out+=c;}slashes=0;}
        out.append(slashes*2,L'\\');return out+L'"';
    }
#else
    pid_t process=-1;
    int input=-1,output=-1;
#endif
    ~Session(){Reset();}
    void Append(const std::string &s){log+=s;if(log.size()>65536)log.erase(0,log.size()-65536);}
    void Reset(){
#ifdef _WIN32
        if(job){CloseHandle(job);job=nullptr;}
        if(process){TerminateProcess(process,0);WaitForSingleObject(process,2000);CloseHandle(process);process=nullptr;}
        if(input){CloseHandle(input);input=nullptr;}if(output){CloseHandle(output);output=nullptr;}
#else
        if(process>0){kill(-process,SIGKILL);kill(process,SIGKILL);waitpid(process,nullptr,0);process=-1;}
        if(input>=0){close(input);input=-1;}if(output>=0){close(output);output=-1;}
#endif
        busy=false;pending.clear();
    }
    void Start(const fs::path &engine,const fs::path &project){
        Reset();Require(fs::is_regular_file(engine),"Missing Appeal executable: "+engine.string());
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE childIn=nullptr,childOut=nullptr;
        try {
            Require(CreatePipe(&childIn,&input,&sa,0)!=0,"Cannot create input pipe");
            Require(CreatePipe(&output,&childOut,&sa,0)!=0,"Cannot create output pipe");
            SetHandleInformation(input,HANDLE_FLAG_INHERIT,0);SetHandleInformation(output,HANDLE_FLAG_INHERIT,0);
            STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=childIn;si.hStdOutput=si.hStdError=childOut;
            PROCESS_INFORMATION pi{};auto command=Quote(engine.wstring())+L" --story-session "+Quote(project.wstring())+L" "+std::wstring(token.begin(),token.end());
            Require(CreateProcessW(engine.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,engine.parent_path().c_str(),&si,&pi)!=0,"Cannot start Appeal test worker");
            process=pi.hProcess;
            job=CreateJobObjectW(nullptr,nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if(job){SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits));if(!AssignProcessToJobObject(job,process)){CloseHandle(job);job=nullptr;}}
            ResumeThread(pi.hThread);CloseHandle(pi.hThread);CloseHandle(childIn);CloseHandle(childOut);
        }catch(...){if(childIn)CloseHandle(childIn);if(childOut)CloseHandle(childOut);Reset();throw;}
#else
        int in[2],out[2];Require(pipe(in)==0,"Cannot create input pipe");if(pipe(out)!=0){close(in[0]);close(in[1]);throw std::runtime_error("Cannot create output pipe");}
        process=fork();
        if(process==0){setsid();dup2(in[0],STDIN_FILENO);dup2(out[1],STDOUT_FILENO);dup2(out[1],STDERR_FILENO);close(in[0]);close(in[1]);close(out[0]);close(out[1]);chdir(engine.parent_path().c_str());execl(engine.c_str(),engine.c_str(),"--story-session",project.c_str(),token.c_str(),nullptr);_exit(127);}
        close(in[0]);close(out[1]);input=in[1];output=out[0];if(process<0){Reset();throw std::runtime_error("Cannot fork test worker");}fcntl(output,F_SETFL,O_NONBLOCK);signal(SIGPIPE,SIG_IGN);
#endif
        Append("Started a fresh test session.\n");
    }
    void Run(const fs::path &engine,const Board &board,const std::string &relative){
        Poll();Require(!busy,"A node is running; stop/reset it first");Require(fs::is_regular_file(board.Path(relative)),"Missing script: "+relative);
#ifdef _WIN32
        if(!process)Start(engine,board.root);
        auto line=relative+"\n";DWORD written=0;Require(WriteFile(input,line.data(),DWORD(line.size()),&written,nullptr)&&written==line.size(),"Worker input closed; reset session");
#else
        if(process<=0)Start(engine,board.root);
        auto line=relative+"\n";Require(write(input,line.data(),line.size())==static_cast<ssize_t>(line.size()),"Worker input closed; reset session");
#endif
        busy=true;Append("Running "+relative+"\n");
    }
    void Poll(){
        char bytes[4096];bool exited=false;
        // Bound work per frame, including a runaway Print loop.
        for(int i=0;i<16;++i){
#ifdef _WIN32
            if(!process)return;
            DWORD available=0,read=0;if(!PeekNamedPipe(output,nullptr,0,nullptr,&available,nullptr)||!available)break;
            if(!ReadFile(output,bytes,std::min<DWORD>(sizeof(bytes),available),&read,nullptr)||!read)break;
            pending.append(bytes,read);
#else
            if(process<=0)return;
            auto count=read(output,bytes,sizeof(bytes));if(count<=0)break;pending.append(bytes,count);
#endif
            size_t end;
            while((end=pending.find('\n'))!=std::string::npos){auto line=pending.substr(0,end);pending.erase(0,end+1);if(!line.empty()&&line.back()=='\r')line.pop_back();
                if(line.rfind(token+" ",0)==0){busy=false;auto result=line.substr(token.size()+1);Append("Node "+result+". No graph links traversed.\n");if(result=="error"){Reset();Append("Failed session retired; run setup again.\n");return;}}
                else Append(line+"\n");
            }
            if(pending.size()>65536){Append(pending);pending.clear();}
        }
#ifdef _WIN32
        if(process)exited=WaitForSingleObject(process,0)==WAIT_OBJECT_0;
#else
        if(process>0)exited=waitpid(process,nullptr,WNOHANG)==process;
#endif
        if(exited){Append(pending);Reset();Append("Test worker exited; next run starts fresh.\n");}
    }
};
}
