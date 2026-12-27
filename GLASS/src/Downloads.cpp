#include "Browser.h"
#include <shobjidl.h>
#include <shlobj.h>
namespace glass {
using namespace wv;
namespace {
using State=Transfer::State;
Str suggested(const Str& path) {
    auto name=cleanLabel(fs::path(path).filename().wstring(),180);
    if(name.empty() || name==L"." || name==L".." || name.find_first_of(L":\\/?*<>|\"")!=Str::npos)
        return L"download.bin";
    return name;
}
bool writableTarget(const fs::path& target,const fs::path& partial) {
    if(!target.is_absolute() || target.root_name().wstring().size()!=2 ||
       GetDriveType(target.root_path().c_str())==DRIVE_REMOTE || target.filename().empty() ||
       target.filename().wstring().find(L':')!=Str::npos)return false;
    std::error_code ec;
    if(!fs::is_directory(target.parent_path(),ec) || ec || fs::exists(target,ec) || ec ||
       fs::exists(partial,ec) || ec)return false;
    return true;
}
}
void Window::offer(Id id,ICoreWebView2DownloadStartingEventArgs* args){
    if(!isActive(id) || offered || permissionRequest || layer==Panel::confirm || IsIconic(h)){
        args->put_Cancel(TRUE);return;
    }
    auto item=std::make_shared<Transfer>();
    ComPtr<ICoreWebView2Deferral> hold;
    if(FAILED(args->get_DownloadOperation(&item->operation)) || !item->operation ||
        FAILED(args->GetDeferral(&hold))){args->put_Cancel(TRUE);return;}
    item->serial=++sequence;item->tab=id;
    Text path,src;
    args->get_ResultFilePath(&path.p);
    item->operation->get_Uri(&src.p);
    item->name=suggested(path.str());item->source=src.str();
    if(auto t=tabs.find(id);t && view(id) && !view(id)->tlsError &&
       (t->pending==item->source || (t->failed && !t->crashed && t->url==item->source))) {
        auto v=view(id);v->downloadNavigation=t->navigation;
        if(t->failed){
            t->url=v->lastDocument;t->message.clear();t->failed=false;
            source(id);history(id);layout();
        }
    }
    item->operation->get_TotalBytesToReceive(&item->total);
    downloads.insert(downloads.begin(),item);
    offered=item;downloadArgs=args;
    auto request=defer(id,hold,[weak=weak_from_this(),pending=std::weak_ptr<Transfer>(item),a=downloadArgs]{
        a->put_Cancel(TRUE);
        if(auto item=pending.lock();item && item->state==State::offered)item->state=State::cancelled;
        if(auto w=weak.lock();w && w->alive)w->later([pending](auto& self){
            if(auto t=pending.lock();t && self.offered==t){
                self.offered.reset();self.downloadArgs.Reset();
                if(self.layer==Panel::confirm && self.prompt==Prompt::download)self.hide();
            }
            if(self.layer==Panel::downloads)self.updatePanel();
        });
    });
    item->request=request;
    request->deadline=GetTickCount64()+120000;
    report("download-offered",id);
    later([item](Window& self){
        if(!self.valid(item->request)){item->request->settle();return;}
        self.leavePageFull();
        if(self.app.probe){
            auto dest=self.app.probe->downloadTo(item->name);
            if(dest)self.startDownload(item,*dest);else self.stopDownload(item);
        }else self.promptUser(Prompt::download);
    });
}
void Window::chooseFile(std::shared_ptr<Transfer> item){
    if(!item || !valid(item->request))return;
    ComPtr<IFileSaveDialog> dialog;
    if(FAILED(CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){
        stopDownload(item);toast(L"Не удалось открыть окно сохранения.");return;
    }
    DWORD opts=0;dialog->GetOptions(&opts);
    dialog->SetOptions(opts|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT|FOS_OVERWRITEPROMPT|
                          FOS_NOCHANGEDIR|FOS_NOREADONLYRETURN);
    dialog->SetTitle(L"Сохранить файл под новым именем");
    dialog->SetFileName(item->name.c_str());
    inCommand=true;
    HRESULT result=dialog->Show(h);
    inCommand=false;
    ComPtr<IShellItem> output; Text dest;
    if(FAILED(result) || FAILED(dialog->GetResult(&output)) || FAILED(output->GetDisplayName(SIGDN_FILESYSPATH,&dest.p))){
        stopDownload(item);return;
    }
    if(!valid(item->request)){stopDownload(item);return;}
    startDownload(item,fs::path(dest.str()));
}
void Window::startDownload(std::shared_ptr<Transfer> item,const fs::path& destination){
    if(!valid(item->request) || offered!=item || !downloadArgs){stopDownload(item);return;}
    auto unique=token();
    if(unique.empty()){stopDownload(item);return;}
    auto partial=destination.parent_path()/(L".GLASS-"+unique+L".partial"+destination.extension().wstring());
    // File checks run outside the STA. The final non-replacing rename is the
    // authoritative conflict check, even if a file appears during a transfer.
    app.onDisk([weak=weak_from_this(),q=&app,pending=std::weak_ptr<Transfer>(item),destination,partial]{
        bool ok=writableTarget(destination,partial);
        q->post([weak,pending,destination,partial,ok]{
            auto w=weak.lock();auto d=pending.lock();
            if(!w || !d || !w->valid(d->request) || w->offered!=d || !w->downloadArgs)return;
            auto fail=[&](Str error){
                d->state=State::failed;d->message=error;d->request->settle();
                w->downloadArgs.Reset();w->offered.reset();
                w->report("download-failed",d->tab);
                if(!w->app.probe)w->show(Panel::downloads,ui::PageButton);
            };
            if(!ok || FAILED(w->downloadArgs->put_ResultFilePath(partial.c_str()))){
                fail(L"Имя занято или папка недоступна");return;
            }
            d->path=destination;d->partial=partial;d->name=destination.filename().wstring();
            EventRegistrationToken t{};
            if(FAILED(d->operation->add_StateChanged(Callback<ICoreWebView2StateChangedEventHandler>(
                [weak,pending](auto*,auto*){
                    auto w=weak.lock();auto transfer=pending.lock();
                    if(w && w->alive && transfer)w->downloadStatus(transfer);
                    return S_OK;
                }).Get(),&t)) || FAILED(d->operation->add_BytesReceivedChanged(
                Callback<ICoreWebView2BytesReceivedChangedEventHandler>([weak,pending](auto* op,auto*){
                    auto w=weak.lock();auto d=pending.lock();
                    if(w && w->alive && d){
                        op->get_BytesReceived(&d->received);
                        if(w->layer==Panel::downloads)w->dirtyPanel=true;
                    }
                    return S_OK;
                }).Get(),&t))){
                fail(L"Не удалось наблюдать за загрузкой");return;
            }
            d->state=State::running;
            d->request->settle([&]{w->downloadArgs->put_Cancel(FALSE);});
            w->downloadArgs.Reset();w->offered.reset();
            w->report("download-running",d->tab);
            w->downloadStatus(d);
            if(!w->app.probe)w->show(Panel::downloads,ui::PageButton);
        });
    });
}
void Window::stopDownload(const std::shared_ptr<Transfer>& item){
    if(!item || !item->active())return;
    item->state=State::cancelled;
    if(item->request && !item->request->done)item->request->settle();
    else if(item->operation)item->operation->Cancel();
    if(offered==item){offered.reset();downloadArgs.Reset();}
    if(alive)report("download-cancelled",item->tab);
    if(alive && layer==Panel::downloads)updatePanel();
}
void Window::downloadStatus(std::shared_ptr<Transfer> item){
    if(!item->operation || !item->active())return;
    COREWEBVIEW2_DOWNLOAD_STATE state{};
    if(FAILED(item->operation->get_State(&state)))return;
    item->operation->get_BytesReceived(&item->received);
    item->operation->get_TotalBytesToReceive(&item->total);
    if(state==COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED){
        auto path=item->path;auto file=item->partial;
        item->operation.Reset();
        app.onDisk([weak=weak_from_this(),q=&app,job=std::weak_ptr<Transfer>(item),path,file]{
            bool moved=!!MoveFileEx(file.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH);
            q->post([weak,job,moved]{
                auto w=weak.lock();auto item=job.lock();
                if(!w || !w->alive || !item)return;
                item->state=moved?State::ready:State::failed;
                if(!moved)item->message=L"Не удалось сохранить. Выберите новое имя";
                if(w->layer==Panel::downloads)w->updatePanel();
                if(!w->app.probe)w->toast(moved?L"Загрузка завершена":item->message);
                w->report(moved?"download-ready":"download-failed",item->tab);
            });
        });
    }else if(state==COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED){
        COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON why{};item->operation->get_InterruptReason(&why);
        if(why==COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_PAUSED){
            item->state=State::paused;
            if(layer==Panel::downloads)dirtyPanel=true;
            report("download-paused",item->tab);
            return;
        }
        item->state=why==COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_CANCELED?State::cancelled:
            (why>=COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_FILE_FAILED && why<=COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_FILE_HASH_MISMATCH)?
            State::failed:State::interrupted;
        if(item->state==State::failed)item->message=L"Запись невозможна или файл заблокирован";
        report(item->state==State::interrupted?"download-interrupted":item->state==State::cancelled?"download-cancelled":"download-failed",item->tab);
    }
    if(layer==Panel::downloads)dirtyPanel=true;
}
} // namespace glass
