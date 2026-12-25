#pragma once
// Native storyboard model, independent of SDL/ImGui and the script interpreter.
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace Storyboard {
namespace fs = std::filesystem;
inline void Require(bool yes, const std::string &why) { if(!yes) throw std::runtime_error(why); }
inline std::string ID() {
    static std::mt19937_64 random(std::random_device{}());
    std::ostringstream out; out << std::hex << std::setfill('0') << std::setw(16) << random() << std::setw(16) << random();
    return out.str();
}
inline bool Valid_ID(const std::string &s) { return s.size()==32 && s.find_first_not_of("0123456789abcdef")==std::string::npos; }
inline fs::path Contained(const fs::path &root, const std::string &relative) {
    fs::path p(relative);
    Require(!relative.empty() && relative.find_first_of("\\:\r\n") == std::string::npos && !p.is_absolute() && !p.has_root_name(), "Expected a project-relative path");
    for(const auto &part:p) Require(part!="..", "Path escapes project");
    auto base=fs::weakly_canonical(root), result=fs::weakly_canonical(base/p);
    auto a=base.begin(), b=result.begin();
    for(; a!=base.end(); ++a,++b) Require(b!=result.end() && *a==*b,"Path escapes project (symlink)");
    return result;
}
inline std::string Read(const fs::path &p) {
    std::ifstream in(p,std::ios::binary); Require(bool(in),"Cannot read "+p.string());
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
inline void Atomic_Write(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    auto temp=path.parent_path()/ (".storyboard-"+ID());
    try {
        { std::ofstream out(temp,std::ios::binary); out.write(text.data(),text.size()); out.flush(); Require(bool(out),"Cannot write storyboard"); }
        bool ok=false;
        for(int i=0;i<6 && !ok;++i) {
#ifdef _WIN32
            ok=MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
            ok=std::rename(temp.c_str(),path.c_str())==0;
#endif
            if(!ok) std::this_thread::sleep_for(std::chrono::milliseconds(40*(i+1)));
        }
        Require(ok,"Cannot replace storyboard; original file preserved: "+path.string());
    } catch(...) { std::error_code ec;fs::remove(temp,ec);throw; }
}

// Small strict JSON value/reader: keeps the original v1 graph schema, including
// unknown fields. No third-party JSON dependency is needed for the native port.
struct JSON {
    enum Type { Null, Boolean, Number, String, Array, Object } type=Null;
    std::string text;
    double number=0;
    std::vector<JSON> array;
    std::map<std::string,JSON> object;
    JSON()=default;
    JSON(const std::string &s):type(String),text(s){}
    JSON(const char *s):JSON(std::string(s)){}
    JSON(double v):type(Number),number(v){}
    static JSON List() { JSON j;j.type=Array;return j; }
    static JSON Dict() { JSON j;j.type=Object;return j; }
    JSON &operator[](const std::string &key) { Require(type==Object,"Expected JSON object");return object[key]; }
    const JSON &at(const std::string &key) const { Require(type==Object,"Expected JSON object");return object.at(key); }
    std::string str() const { Require(type==String,"Expected JSON string");return text; }
    double num() const { Require(type==Number && std::isfinite(number),"Expected finite JSON number");return number; }
    static void UTF8(std::string &s,unsigned c) {
        if(c<128)s+=char(c);
        else if(c<2048){s+=char(0xc0|(c>>6));s+=char(0x80|(c&63));}
        else if(c<65536){s+=char(0xe0|(c>>12));s+=char(0x80|((c>>6)&63));s+=char(0x80|(c&63));}
        else {s+=char(0xf0|(c>>18));s+=char(0x80|((c>>12)&63));s+=char(0x80|((c>>6)&63));s+=char(0x80|(c&63));}
    }
    struct Reader;
    static JSON Parse(const std::string &s);
    static std::string Quote(const std::string &s) {
        std::ostringstream out;out<<'"';
        for(unsigned char c:s) {
            if(c=='"'||c=='\\')out<<'\\'<<char(c);
            else if(c<32)out<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<unsigned(c);
            else out<<char(c);
        }
        return out.str()+'"';
    }
    std::string Dump() const {
        if(type==Null)return "null";
        if(type==String)return Quote(text);
        if(type==Boolean)return text;
        if(type==Number){Require(std::isfinite(number),"Non-finite number");std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(17)<<number;return s.str();}
        std::string s=type==Array?"[":"{";bool first=true;
        if(type==Array)for(auto &v:array){if(!first)s+=",";first=false;s+=v.Dump();}
        else for(auto &v:object){if(!first)s+=",";first=false;s+=Quote(v.first)+":"+v.second.Dump();}
        return s+(type==Array?"]":"}");
    }
};
struct JSON::Reader {
    const std::string &s;size_t pos=0;
    void Space(){while(pos<s.size() && (s[pos]==' '||s[pos]=='\t'||s[pos]=='\n'||s[pos]=='\r'))++pos;}
    char Take(){Require(pos<s.size(),"Incomplete JSON");return s[pos++];}
    void Expect(char c){Space();Require(Take()==c,"Invalid JSON syntax");}
    unsigned Hex(){unsigned n=0;for(int i=0;i<4;++i){char c=Take();int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;Require(v>=0,"Invalid unicode escape");n=n*16+v;}return n;}
    std::string String(){
        Expect('"');std::string out;
        for(;;){unsigned char c=Take();if(c=='"')break;Require(c>=32,"Control character in JSON");
            if(c!='\\'){out+=char(c);continue;}
            c=Take();switch(c){case '"':case '\\':case '/':out+=char(c);break;
            case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;case 'b':out+='\b';break;case 'f':out+='\f';break;
            case 'u': {unsigned cp=Hex();if(cp>=0xd800 && cp<=0xdbff){Require(Take()=='\\'&&Take()=='u',"Missing unicode surrogate");unsigned low=Hex();Require(low>=0xdc00&&low<=0xdfff,"Invalid unicode surrogate");cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);}else Require(cp<0xdc00||cp>0xdfff,"Invalid unicode surrogate");UTF8(out,cp);break;}
            default:throw std::runtime_error("Invalid JSON escape");}
        }return out;
    }
    JSON Value(int depth=0){
        Require(depth<64,"JSON nesting limit");Space();Require(pos<s.size(),"Missing JSON value");char c=s[pos];
        if(c=='"')return JSON(String());
        if(c=='['||c=='{'){
            ++pos;JSON j=c=='['?JSON::List():JSON::Dict();char end=c=='['?']':'}';Space();
            if(pos<s.size()&&s[pos]==end){++pos;return j;}
            for(;;){if(c=='[')j.array.push_back(Value(depth+1));else{auto key=String();Expect(':');Require(!j.object.count(key),"Duplicate JSON key");j.object.emplace(key,Value(depth+1));}
                Space();char sep=Take();if(sep==end)break;Require(sep==',',"Invalid JSON separator");}
            return j;
        }
        for(auto literal:{"null","true","false"})if(s.compare(pos,std::char_traits<char>::length(literal),literal)==0){pos+=std::char_traits<char>::length(literal);JSON j;if(literal[0]!='n'){j.type=JSON::Boolean;j.text=literal;}return j;}
        size_t start=pos;
        if(s[pos]=='-')++pos;
        Require(pos<s.size(),"Invalid JSON number");
        if(s[pos]=='0')++pos;else {Require(s[pos]>='1'&&s[pos]<='9',"Invalid JSON number");while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9')++pos;}
        if(pos<s.size()&&s[pos]=='.'){++pos;size_t at=pos;while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9')++pos;Require(pos>at,"Invalid fraction");}
        if(pos<s.size()&&(s[pos]=='e'||s[pos]=='E')){++pos;if(pos<s.size()&&(s[pos]=='+'||s[pos]=='-'))++pos;size_t at=pos;while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9')++pos;Require(pos>at,"Invalid exponent");}
        std::istringstream input(s.substr(start,pos-start));input.imbue(std::locale::classic());double value;input>>value;Require(bool(input)&&std::isfinite(value),"Invalid numeric value");return JSON(value);
    }
};
inline JSON JSON::Parse(const std::string &s){Reader reader{s};auto j=reader.Value();reader.Space();Require(reader.pos==s.size(),"Trailing JSON content");return j;}

struct Board {
    fs::path root;
    JSON data;
    bool dirty=false;
    explicit Board(const fs::path &folder):root(fs::canonical(folder)) {
        Require(fs::is_directory(root),"Select a project directory");auto file=Path("Docs/Storyboards/storyboard.json");
        data=fs::exists(file)?JSON::Parse(Read(file)):JSON::Parse("{\"version\":1,\"nodes\":[],\"edges\":[],\"setup\":null,\"view\":[40,40,1]}");Validate();
    }
    fs::path Path(const std::string &p) const {return Contained(root,p);}
    JSON &Node(const std::string &id){for(auto &n:data["nodes"].array)if(n.at("id").str()==id)return n;throw std::runtime_error("Node not found: "+id);}
    void Validate() const {
        Require(data.at("version").num()==1,"Unsupported storyboard version");
        Require(data.at("nodes").type==JSON::Array&&data.at("edges").type==JSON::Array,"Invalid graph arrays");
        std::set<std::string> ids,paths,edges;
        for(auto &n:data.at("nodes").array){
            auto id=n.at("id").str();Require(Valid_ID(id)&&ids.insert(id).second,"Invalid or duplicate node ID");
            auto file=Path(n.at("script").str());auto ext=file.extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return std::tolower(c);});
            Require(ext==".appeal"&&paths.insert(file.generic_string()).second,"Invalid or duplicate node script");
            n.at("title").str();n.at("description").str();auto image=n.at("image").str();if(!image.empty())Path(image);
            auto &p=n.at("position");Require(p.type==JSON::Array&&p.array.size()==2,"Invalid node position");for(auto &v:p.array)v.num();
        }
        for(auto &e:data.at("edges").array){
            Require(edges.insert(e.at("id").str()).second,"Duplicate edge ID");
            Require(ids.count(e.at("source").str())&&ids.count(e.at("target").str()),"Broken graph edge");
            auto kind=e.at("kind").str();Require(kind=="unconditional"||kind=="decision"||kind=="event"||kind=="random","Invalid transition kind");e.at("label").str();e.at("condition").str();
        }
        auto &setup=data.at("setup");Require(setup.type==JSON::Null || ids.count(setup.str()),"Missing setup node");
        auto &view=data.at("view");Require(view.type==JSON::Array&&view.array.size()==3,"Invalid board view");for(auto &v:view.array)v.num();Require(view.array[2].num()>=.2&&view.array[2].num()<=3,"Invalid zoom");
    }
    void Save(){Validate();Atomic_Write(Path("Docs/Storyboards/storyboard.json"),data.Dump()+"\n");dirty=false;}
    // The editor uses a 190 x 120 card. New scenes extend the timeline to
    // the right of every existing card, independent of viewport pan/zoom.
    static constexpr double Timeline_X_Step=280,Timeline_Y_Step=170;
    std::array<double,2> Next_Position() const {
        double x=80,y=80;
        bool first=true;
        for(auto &n:data.at("nodes").array){
            auto &p=n.at("position").array;
            if(first||p[0].num()+Timeline_X_Step>=x){
                x=p[0].num()+Timeline_X_Step;y=p[1].num();first=false;
            }
        }
        return {x,y};
    }
    // Explicit, reversible layout operation. Keep IDs, links and scripts
    // untouched. Parallel branches share a chronological column; a merge
    // follows its longest incoming branch. Cycles keep their return links.
    void Arrange_Timeline(){
        auto &nodes=data["nodes"].array;
        const size_t count=nodes.size();
        if(!count)return;
        std::map<std::string,size_t> index;
        for(size_t i=0;i<count;++i)index.emplace(nodes[i].at("id").str(),i);
        std::vector<std::vector<size_t>> out(count),neighbors(count);
        std::vector<size_t> incoming(count,0),rank(count,0);
        for(auto &e:data["edges"].array){
            size_t a=index.at(e.at("source").str()),b=index.at(e.at("target").str());
            if(a==b)continue;
            out[a].push_back(b);neighbors[a].push_back(b);neighbors[b].push_back(a);++incoming[b];
        }
        size_t setup=count;
        if(data["setup"].type!=JSON::Null)setup=index.at(data["setup"].str());
        std::vector<size_t> starts;
        if(setup<count)starts.push_back(setup);
        for(size_t i=0;i<count;++i)if(i!=setup)starts.push_back(i);
        std::vector<bool> seen(count,false);
        std::vector<std::vector<size_t>> columns;
        for(auto start:starts){
            if(seen[start])continue;
            // Keep each weakly connected component contiguous; standalone
            // unlinked cards therefore follow in creation order.
            std::vector<size_t> component{start};seen[start]=true;
            for(size_t j=0;j<component.size();++j)
                for(auto n:neighbors[component[j]])if(!seen[n]){seen[n]=true;component.push_back(n);}
            std::set<size_t> remaining(component.begin(),component.end()),ready;
            for(auto n:component)if(!incoming[n])ready.insert(n);
            const size_t base=columns.size();
            bool first=true;
            while(!remaining.empty()){
                // For a cycle, choose its earliest card deterministically;
                // all untouched forward edges still advance the timeline.
                size_t n=first&&start==setup?setup:(ready.empty()?*remaining.begin():*ready.begin());
                first=false;remaining.erase(n);ready.erase(n);
                const size_t col=base+rank[n];
                if(columns.size()<=col)columns.resize(col+1);
                columns[col].push_back(n);
                for(auto dest:out[n])if(remaining.count(dest)){
                    rank[dest]=std::max(rank[dest],rank[n]+1);
                    if(--incoming[dest]==0)ready.insert(dest);
                }
            }
        }
        size_t maxRows=0;
        for(auto &column:columns)maxRows=std::max(maxRows,column.size());
        for(size_t c=0;c<columns.size();++c){
            auto &column=columns[c];std::sort(column.begin(),column.end());
            double top=80+(maxRows-column.size())*Timeline_Y_Step/2;
            for(size_t row=0;row<column.size();++row){
                auto &p=nodes[column[row]]["position"].array;
                p[0]=80+c*Timeline_X_Step;p[1]=top+row*Timeline_Y_Step;
            }
        }
        dirty=true;
    }
    std::string Create(const std::string &title){
        auto id=ID(), relative="Appeal/Story/node_"+id+".appeal";auto file=Path(relative);fs::create_directories(file.parent_path());
        // Native exclusive creation: never truncate an existing gameplay file.
        auto body="// Storyboard node "+id+". Edit this real script freely.\nPrint \"Story placeholder "+id+"\"\nReturn\n";
#ifdef _WIN32
        HANDLE out=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        Require(out!=INVALID_HANDLE_VALUE,"Cannot exclusively create node script");
        DWORD written=0;bool ok=WriteFile(out,body.data(),DWORD(body.size()),&written,nullptr)&&written==body.size();
        if(ok)ok=FlushFileBuffers(out)!=0;
        CloseHandle(out);
#else
        int out=open(file.c_str(),O_WRONLY|O_CREAT|O_EXCL,0666);Require(out>=0,"Cannot exclusively create node script");
        bool ok=write(out,body.data(),body.size())==static_cast<ssize_t>(body.size());
        if(ok)ok=fsync(out)==0;
        close(out);
#endif
        Require(ok,"Cannot write placeholder; file preserved for recovery");
        JSON n=JSON::Dict();n["id"]=id;n["title"]=title;n["description"]="";n["image"]="";n["script"]=relative;n["position"]=JSON::Parse("[80,80]");auto next=Next_Position();n["position"].array[0]=next[0];n["position"].array[1]=next[1];
        data["nodes"].array.push_back(n);dirty=true;return id;
    }
    std::string Link(const std::string &from,const std::string &to){
        Node(from);Node(to);JSON e=JSON::Dict();auto id=ID();e["id"]=id;e["source"]=from;e["target"]=to;e["kind"]="unconditional";e["label"]="";e["condition"]="";data["edges"].array.push_back(e);dirty=true;return id;
    }
    void Delete(const std::string &id){
        Node(id);auto &nodes=data["nodes"].array;nodes.erase(std::remove_if(nodes.begin(),nodes.end(),[&](auto &n){return n.at("id").str()==id;}),nodes.end());
        auto &edges=data["edges"].array;edges.erase(std::remove_if(edges.begin(),edges.end(),[&](auto &e){return e.at("source").str()==id||e.at("target").str()==id;}),edges.end());
        if(data["setup"].type!=JSON::Null&&data["setup"].str()==id)data["setup"]=JSON();
        dirty=true;
    }
    void Attach(const std::string &id,const fs::path &source){
        Node(id);Require(fs::is_regular_file(source),"Reference image is missing");
        auto relative="Docs/Storyboards/Images/"+ID()+source.extension().string();auto dest=Path(relative);fs::create_directories(dest.parent_path());fs::copy_file(source,dest);Node(id)["image"]=relative;dirty=true;
    }
    std::string Snapshot(){
        Save();auto dest=Path("Docs/Storyboards/Archives/"+ID());fs::create_directories(dest);Atomic_Write(dest/"storyboard.json",data.Dump()+"\n");
        for(auto &n:data["nodes"].array){auto src=Path(n.at("script").str());if(fs::is_regular_file(src))fs::copy_file(src,dest/(n.at("id").str()+".appeal"));}return dest.generic_string();
    }
    std::string Diagnostics() const {
        std::string result;for(auto &n:data.at("nodes").array)for(auto key:{"script","image"}){auto path=n.at(key).str();if(!path.empty()&&!fs::is_regular_file(Path(path)))result+="Missing "+std::string(key)+": "+path+"\n";}return result;
    }
};
}
