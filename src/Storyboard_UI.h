#pragma once
// Included by each SDL/ImGui Graphics backend after its texture and GUI types.
#include "Storyboard_Model.h"
#include "Storyboard_Session.h"
#include <memory>

namespace Storyboard_UI {
using namespace Storyboard;
struct State {
    std::unique_ptr<Board> board;
    Session session;
    std::string selected, linking, edge, error, status="Open a game project to begin.", initial, engine;
    std::string project_input, image_input;
    bool initialized=false;
    float canvas_width=0,canvas_height=0;
    void Open(fs::path path){
        Require(!board||!board->dirty,"Save or reload the current board before switching projects");
        if(path.filename()=="App.json")path=path.parent_path();
        auto next=std::make_unique<Board>(path);session.Reset();board=std::move(next);selected.clear();linking.clear();edge.clear();project_input=board->root.generic_string();error.clear();status="Opened storyboard. "+board->Diagnostics();
    }
    Board &Current(){Require(bool(board),"Open a project first");return *board;}
    JSON &Selected(){Require(!selected.empty(),"Select a card first");return Current().Node(selected);}
    std::string Act(const std::string &action,const std::string &value){
        error.clear();
        try {
            if(action=="Open"){Open(fs::u8path(value));return "1";}
            if(action=="Reset"){session.Reset();status="Test session reset. Run setup to initialize variables.";return "1";}
            if(action=="Poll"){session.Poll();return session.busy?"running":"idle";}
            auto &b=Current();
            if(action=="Create"){
                selected=b.Create(value.empty()?"New scene":value);
                auto &view=b.data["view"].array;
                const auto &position=b.Node(selected)["position"].array;
                const double zoom=view[2].num(), x=position[0].num()*zoom, y=position[1].num()*zoom;
                // Pan just enough to reveal an appended node; do not change zoom.
                if(canvas_width>60){
                    if(x+view[0].num()+190*zoom>canvas_width-30)view[0]=canvas_width-30-190*zoom-x;
                    if(x+view[0].num()<30)view[0]=30-x;
                }
                if(canvas_height>60){
                    if(y+view[1].num()+120*zoom>canvas_height-30)view[1]=canvas_height-30-120*zoom-y;
                    if(y+view[1].num()<30)view[1]=30-y;
                }
                b.Save();status="Created a real Appeal script to the right.";return selected;
            }
            if(action=="Arrange_Timeline"){b.Arrange_Timeline();status="Arranged scenes left to right; scripts and links unchanged.";return "1";}
            if(action=="Select"){b.Node(value);selected=value;edge.clear();return selected;}
            if(action=="Save"){b.Save();status="Saved graph. "+b.Diagnostics();return "1";}
            if(action=="Reload"){auto path=b.root;session.Reset();auto next=std::make_unique<Board>(path);board=std::move(next);selected.clear();edge.clear();linking.clear();status="Reloaded saved board.";return "1";}
            if(action=="Snapshot"){status="Snapshot: "+b.Snapshot();return status;}
            if(action=="Clear_Setup"){b.data["setup"]=JSON();b.dirty=true;return "1";}
            if(action=="Run_Setup"){Require(b.data["setup"].type!=JSON::Null,"Designate a setup card first");session.Run(fs::u8path(engine),b,b.Node(b.data["setup"].str()).at("script").str());return "1";}
            if(action=="Set_View"){auto old=b.data["view"];b.data["view"]=JSON::Parse(value);try{b.Validate();}catch(...){b.data["view"]=old;throw;}b.dirty=true;return "1";}
            if(action=="Unlink"){auto &v=b.data["edges"].array;auto it=std::find_if(v.begin(),v.end(),[&](auto &e){return e.at("id").str()==value;});Require(it!=v.end(),"Edge not found");v.erase(it);edge.clear();b.dirty=true;return "1";}
            if(action=="Set_Edge"){
                auto next=JSON::Parse(value);auto &v=b.data["edges"].array;auto it=std::find_if(v.begin(),v.end(),[&](auto &e){return e.at("id").str()==next.at("id").str();});Require(it!=v.end(),"Edge not found");
                auto old=*it;*it=next;try{b.Validate();}catch(...){*it=old;throw;}b.dirty=true;return "1";
            }
            auto &n=Selected();
            if(action=="Set_Title"||action=="Set_Description"){n[action=="Set_Title"?"title":"description"]=value;b.dirty=true;return "1";}
            if(action=="Set_Position"){auto old=n["position"];n["position"]=JSON::Parse(value);try{b.Validate();}catch(...){n["position"]=old;throw;}b.dirty=true;return "1";}
            if(action=="Attach"){b.Attach(selected,fs::u8path(value));return "1";}
            if(action=="Link"){edge=b.Link(selected,value);return edge;}
            if(action=="Setup"){b.data["setup"]=selected;b.dirty=true;return "1";}
            if(action=="Delete"){b.Delete(selected);selected.clear();edge.clear();status="Removed card and links; script and reference files kept.";return "1";}
            if(action=="Run"){session.Run(fs::u8path(engine),b,n.at("script").str());return "1";}
            if(action=="Edit_Script"){
                auto file=b.Path(n.at("script").str());Require(fs::is_regular_file(file),"Missing script: "+file.string());
#ifdef _WIN32
                auto args=Session::Quote(L"notepad.exe")+L" "+Session::Quote(file.wstring());STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
                Require(CreateProcessW(nullptr,args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)!=0,"Cannot open script editor");CloseHandle(pi.hProcess);CloseHandle(pi.hThread);
#else
                auto pid=fork();if(pid==0){if(fork()>0)_exit(0);execlp("xdg-open","xdg-open",file.c_str(),nullptr);_exit(127);}if(pid>0)waitpid(pid,nullptr,0);
#endif
                return "1";
            }
            throw std::runtime_error("Unknown storyboard action: "+action);
        }catch(const std::exception &e){error=e.what();status=error;
        return "";}
    }
    std::string Value(const std::string &field){
        if(field=="Error")return error;
        if(field=="Status")return status;
        if(field=="Selected")return selected;
        if(field=="Busy")return session.busy?"1":"0";
        if(field=="Output")return session.log;
        if(!board)return "";
        if(field=="Project")return board->root.generic_string();
        if(field=="Dirty")return board->dirty?"1":"0";
        if(field=="Data")return board->data.Dump();
        if(field=="Node_Count")return std::to_string(board->data["nodes"].array.size());
        if(field=="Edge_Count")return std::to_string(board->data["edges"].array.size());
        if(!selected.empty()&&field=="Script")return board->Node(selected).at("script").str();
        return "";
    }
};
inline std::map<std::string,State> states;
inline fs::path Safe_Path(State &s,const std::string &relative){
    try{return s.Current().Path(relative);}
    catch(const std::exception &e){s.error=e.what();s.status=s.error;return {};}
}

// ImGui's resize callback edits strings without truncating existing long notes.
inline int Resize(ImGuiInputTextCallbackData *data){auto *text=static_cast<std::string*>(data->UserData);text->resize(data->BufTextLen);data->Buf=text->data();return 0;}
inline bool Text(const char *label,std::string &value,bool multiline=false){
    auto flags=ImGuiInputTextFlags_CallbackResize;
    if(multiline)return ImGui::InputTextMultiline(label,value.data(),value.capacity()+1,ImVec2(-1,100),flags,Resize,&value);
    return ImGui::InputText(label,value.data(),value.capacity()+1,flags,Resize,&value);
}
inline void Fit(State &s,ImVec2 area){
    auto &b=s.Current();if(b.data["nodes"].array.empty())return;
    double left=1e30,top=1e30,right=-1e30,bottom=-1e30;
    for(auto &n:b.data["nodes"].array){auto &p=n["position"].array;left=std::min(left,p[0].num());top=std::min(top,p[1].num());right=std::max(right,p[0].num()+190);bottom=std::max(bottom,p[1].num()+120);}
    double z=std::clamp(std::min((area.x-60)/(right-left),(area.y-60)/(bottom-top)),.2,2.);
    auto &v=b.data["view"].array;v[0]=30-left*z;v[1]=30-top*z;v[2]=z;b.dirty=true;
}
inline void Canvas(State &s){
    auto &b=s.Current();ImGui::BeginChild("Graph",ImVec2(0,0),true,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    auto origin=ImGui::GetCursorScreenPos();auto area=ImGui::GetContentRegionAvail();area.x=std::max(50.f,area.x);area.y=std::max(50.f,area.y);s.canvas_width=area.x;s.canvas_height=area.y;
    ImGui::InvisibleButton("Canvas",area,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight|ImGuiButtonFlags_MouseButtonMiddle);
    bool hovered=ImGui::IsItemHovered();auto &io=ImGui::GetIO();auto &view=b.data["view"].array;
    double ox=view[0].num(),oy=view[1].num(),zoom=view[2].num();
    if(hovered&&io.MouseWheel!=0){double z=std::clamp(zoom*std::pow(1.15,io.MouseWheel),.2,3.);ox=io.MousePos.x-origin.x-(io.MousePos.x-origin.x-ox)*z/zoom;oy=io.MousePos.y-origin.y-(io.MousePos.y-origin.y-oy)*z/zoom;zoom=z;b.dirty=true;}
    if(ImGui::IsItemActive()&&(ImGui::IsMouseDragging(1,0)||ImGui::IsMouseDragging(2,0))){ox+=io.MouseDelta.x;oy+=io.MouseDelta.y;b.dirty=true;}
    view[0]=ox;view[1]=oy;view[2]=zoom;
    auto point=[&](JSON &n){auto &p=n["position"].array;return ImVec2(origin.x+float(ox+p[0].num()*zoom),origin.y+float(oy+p[1].num()*zoom));};
    auto *draw=ImGui::GetWindowDrawList();draw->PushClipRect(origin,ImVec2(origin.x+area.x,origin.y+area.y),true);
    draw->AddRectFilled(origin,ImVec2(origin.x+area.x,origin.y+area.y),IM_COL32(23,33,44,255));
    float step=float(40*zoom);for(float x=std::fmod(float(ox),step);x<area.x;x+=step)draw->AddLine(ImVec2(origin.x+x,origin.y),ImVec2(origin.x+x,origin.y+area.y),IM_COL32(37,49,61,255));
    for(float y=std::fmod(float(oy),step);y<area.y;y+=step)draw->AddLine(ImVec2(origin.x,origin.y+y),ImVec2(origin.x+area.x,origin.y+y),IM_COL32(37,49,61,255));
    for(auto &e:b.data["edges"].array){
        auto a=point(b.Node(e.at("source").str())),d=point(b.Node(e.at("target").str()));
        const bool forward=d.x>a.x+float(190*zoom);
        ImVec2 c1,c2;
        if(forward){
            a.x+=float(190*zoom);a.y+=float(60*zoom);d.y+=float(60*zoom);
            c1=ImVec2(a.x+float(90*zoom),a.y);c2=ImVec2(d.x-float(90*zoom),d.y);
        }else{
            // Return links loop above their cards instead of drawing across
            // the source or destination body; the target arrow points down.
            a.x+=float(135*zoom);d.x+=float(55*zoom);
            float top=std::min(a.y,d.y)-float(105*zoom);
            c1=ImVec2(a.x,top);c2=ImVec2(d.x,top);
        }
        auto color=e.at("id").str()==s.edge?IM_COL32(255,200,80,255):IM_COL32(130,178,211,255);
        draw->AddBezierCubic(a,c1,c2,d,color,2.f);
        if(forward)draw->AddTriangleFilled(d,ImVec2(d.x-10,d.y-5),ImVec2(d.x-10,d.y+5),color);
        else draw->AddTriangleFilled(d,ImVec2(d.x-5,d.y-10),ImVec2(d.x+5,d.y-10),color);
        auto label=e.at("label").str();if(label.empty())label=e.at("kind").str();
        draw->AddText(ImVec2((a.x+3*c1.x+3*c2.x+d.x)/8,(a.y+3*c1.y+3*c2.y+d.y)/8-15),color,label.c_str());
    }
    std::string hit;
    for(auto &n:b.data["nodes"].array){
        auto p=point(n);ImVec2 end(p.x+float(190*zoom),p.y+float(120*zoom));auto id=n.at("id").str();
        std::error_code file_error;
        bool missing=!fs::is_regular_file(Safe_Path(s,n.at("script").str()),file_error);
        draw->AddRectFilled(p,end,missing?IM_COL32(99,51,51,255):IM_COL32(44,65,86,255),6);
        draw->AddRect(p,end,id==s.selected?IM_COL32(255,206,102,255):IM_COL32(111,148,178,255),6,0,id==s.selected?3.f:1.f);
        std::string title=n.at("title").str();if(b.data["setup"].type!=JSON::Null&&b.data["setup"].str()==id)title="[SETUP] "+title;
        draw->PushClipRect(p,end,true);draw->AddText(ImGui::GetFont(),std::max(9.f,float(14*zoom)),ImVec2(p.x+8,p.y+6),IM_COL32_WHITE,title.c_str(),nullptr,float(174*zoom));
        auto image=n.at("image").str();
        if(!image.empty()){
            auto file=Safe_Path(s,image);auto key="Storyboard:"+file.generic_string();
            auto found=Textures.find(key);
            if(found==Textures.end()&&!file.empty()&&fs::is_regular_file(file,file_error)){
                Texture_State texture;texture.File=file.string();texture.Texture=Load_GL_Texture_File(texture.File,&texture.Width,&texture.Height);
                if(texture.Texture)found=Textures.emplace(key,std::move(texture)).first;
            }
            if(found!=Textures.end()){
                auto &t=found->second;float scale=std::min(float(174*zoom)/std::max(1,t.Width),float(65*zoom)/std::max(1,t.Height));
                draw->AddImage((ImTextureID)(intptr_t)t.Texture,ImVec2(p.x+8,p.y+float(47*zoom)),ImVec2(p.x+8+t.Width*scale,p.y+float(47*zoom)+t.Height*scale));
            }else draw->AddText(ImVec2(p.x+8,p.y+float(65*zoom)),IM_COL32(255,200,80,255),"Reference unavailable");
        }
        if(missing)draw->AddText(ImVec2(p.x+8,p.y+float(100*zoom)),IM_COL32(255,200,80,255),"Missing script");
        draw->PopClipRect();
        if(hovered&&io.MousePos.x>=p.x&&io.MousePos.y>=p.y&&io.MousePos.x<=end.x&&io.MousePos.y<=end.y)hit=id;
    }
    draw->PopClipRect();
    if(hovered&&ImGui::IsMouseClicked(0)){
        if(!s.linking.empty()&&!hit.empty()){
            s.selected=s.linking;s.Act("Link",hit);s.linking.clear();
        }else{
            s.linking.clear();s.selected=hit;s.edge.clear();
        }
    }
    if(ImGui::IsItemActive()&&ImGui::IsMouseDragging(0,0)&&!s.selected.empty()){
        auto &p=b.Node(s.selected)["position"].array;p[0]=p[0].num()+io.MouseDelta.x/zoom;p[1]=p[1].num()+io.MouseDelta.y/zoom;b.dirty=true;
    }
    ImGui::EndChild();
}
inline void Render(const std::string &name){
    auto &s=states[name];s.session.Poll();ImGui::PushID(name.c_str());
    if(!s.initialized){s.initialized=true;s.project_input=s.initial;if(!s.initial.empty())s.Act("Open",s.initial);}
    Text("Project folder / App.json",s.project_input);
    ImGui::SameLine();if(ImGui::Button("Open project"))s.Act("Open",s.project_input);
    ImGui::SameLine();if(ImGui::Button("Projects"))ImGui::OpenPopup("Project list");
    if(ImGui::BeginPopup("Project list")){
        auto folder=fs::u8path(s.engine).parent_path()/"Apps/Games";
        std::error_code ec;for(fs::directory_iterator i(folder,ec),end;i!=end;i.increment(ec)){if(ec)break;if(i->is_directory()&&ImGui::Selectable(i->path().filename().string().c_str()))s.Act("Open",i->path().generic_string());}
        ImGui::TextUnformatted("Other projects: enter their folder path above.");ImGui::EndPopup();
    }
    if(!s.board){ImGui::TextWrapped("%s",s.status.c_str());ImGui::TextUnformatted("Choose a game project. Existing JSON storyboards open without conversion.");ImGui::PopID();return;}
    const auto initialArea=ImGui::GetContentRegionAvail();
    const ImVec2 fitArea(s.canvas_width>0?s.canvas_width:std::max(150.f,initialArea.x-350),
                         s.canvas_height>0?s.canvas_height:std::max(130.f,initialArea.y-160));
    if(ImGui::Button("New node"))s.Act("Create","New scene");
    ImGui::SameLine();
    if(ImGui::Button("Save"))s.Act("Save","");
    ImGui::SameLine();
    if(ImGui::Button("Snapshot"))s.Act("Snapshot","");
    ImGui::SameLine();
    if(ImGui::Button("Fit board"))Fit(s,fitArea);
    ImGui::SameLine();
    if(ImGui::Button("Arrange timeline")){
        if(s.Act("Arrange_Timeline","")=="1")
            Fit(s,fitArea);
    }
    ImGui::SameLine();
    if(ImGui::Button("Run node"))s.Act("Run","");
    ImGui::SameLine();
    if(ImGui::Button("Run setup"))s.Act("Run_Setup","");
    ImGui::SameLine();
    if(ImGui::Button("Stop / reset"))s.Act("Reset","");
    ImGui::SameLine();
    if(ImGui::Button("Reload saved"))ImGui::OpenPopup("Discard unsaved edits?");
    if(ImGui::BeginPopupModal("Discard unsaved edits?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Reload the saved graph? Script edits will be kept.");if(ImGui::Button("Reload")){s.Act("Reload","");ImGui::CloseCurrentPopup();}ImGui::SameLine();if(ImGui::Button("Cancel"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
    }
    ImGui::Text("%s%s | %s",s.board->dirty?"* Unsaved | ":"",s.session.busy?"RUNNING":"Ready",s.status.c_str());
    ImGui::TextUnformatted(s.linking.empty()?"Drag cards | Right/middle drag: pan | Wheel: zoom | Save keeps scripts unchanged":"Click a destination card to link; click empty space to cancel.");
    float height=std::max(130.f,ImGui::GetContentRegionAvail().y-125);
    ImGui::BeginChild("Board area",ImVec2(std::max(150.f,ImGui::GetContentRegionAvail().x-350),height),false);Canvas(s);ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Node details",ImVec2(0,height),true);
    if(!s.selected.empty()){
        auto &b=*s.board;auto &n=b.Node(s.selected);ImGui::TextWrapped("ID: %s",s.selected.c_str());
        if(Text("Title",n["title"].text))b.dirty=true;
        ImGui::TextUnformatted("Planning notes");if(Text("##Notes",n["description"].text,true))b.dirty=true;
        ImGui::TextWrapped("Script: %s",n.at("script").text.c_str());
        if(ImGui::Button("Open real script"))s.Act("Edit_Script","");
        ImGui::TextUnformatted("Image file to copy");ImGui::SetNextItemWidth(-1);Text("##Image_source",s.image_input);
        if(ImGui::Button("Attach thumbnail"))s.Act("Attach",s.image_input);
        ImGui::TextWrapped("Reference: %s",n.at("image").text.c_str());
        if(ImGui::Button("Designate setup"))s.Act("Setup","");
    ImGui::SameLine();if(ImGui::Button("Clear setup"))s.Act("Clear_Setup","");
        if(ImGui::Button("Link to..."))s.linking=s.selected;
        ImGui::SameLine();if(ImGui::Button("Remove card"))ImGui::OpenPopup("Remove card?");
        if(ImGui::BeginPopupModal("Remove card?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            ImGui::TextUnformatted("Remove this card and its links?\nIts script and image files will be kept.");
            if(ImGui::Button("Remove")){s.Act("Delete","");ImGui::CloseCurrentPopup();}ImGui::SameLine();if(ImGui::Button("Cancel"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
        }
        ImGui::Separator();ImGui::TextUnformatted("Outgoing links");
        for(auto &e:b.data["edges"].array)if(e.at("source").str()==s.selected){
            auto id=e.at("id").str();auto label=b.Node(e.at("target").str()).at("title").str()+"##"+id;if(ImGui::Selectable(label.c_str(),s.edge==id))s.edge=id;
        }
        if(!s.edge.empty())for(auto &e:b.data["edges"].array)if(e.at("id").str()==s.edge){
            auto &kind=e["kind"].text;
            if(ImGui::BeginCombo("Transition",kind.c_str())){for(auto k:{"unconditional","decision","event","random"})if(ImGui::Selectable(k,kind==k)){kind=k;b.dirty=true;}ImGui::EndCombo();}
            if(Text("Label",e["label"].text))b.dirty=true;
            if(Text("Condition / outcome",e["condition"].text))b.dirty=true;
            ImGui::TextWrapped("Conditions are planning metadata; running a node does not follow links.");
            if(ImGui::Button("Unlink")){s.Act("Unlink",s.edge);break;}
        }
    }else ImGui::TextWrapped("Select a card to edit its details. New node creates its actual Appeal script immediately.");
    ImGui::EndChild();
    ImGui::BeginChild("Test output",ImVec2(0,0),true);ImGui::TextUnformatted(s.session.log.c_str());ImGui::EndChild();ImGui::PopID();
}
}

extern "C" void GUI_Storyboard(std::string Name,std::string Project,std::string Engine){
    auto &s=Storyboard_UI::states[Name];if(!s.initialized)s.initial=Project;s.engine=Engine;
    GUI_Command command;command.Kind="Storyboard";command.Name=Name;GUI_Commands.push_back(std::move(command));
}
extern "C" std::string GUI_Storyboard_Command(std::string Name,std::string Action,std::string Value){return Storyboard_UI::states[Name].Act(Action,Value);}
extern "C" std::string GUI_Storyboard_Value(std::string Name,std::string Field){return Storyboard_UI::states[Name].Value(Field);}
extern "C" bool GUI_Storyboard_Close(std::string Name){
    auto found=Storyboard_UI::states.find(Name);if(found==Storyboard_UI::states.end())return true;
    auto &s=found->second;s.session.Reset();if(s.board&&s.board->dirty&&s.Act("Save","").empty())return false;Storyboard_UI::states.erase(found);return true;
}
