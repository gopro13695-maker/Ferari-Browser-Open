#include "helly/Agent.h"
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>
using namespace glass;
using namespace glass::helly;
namespace glass::helly {std::string fixtureCa;}

int main(int argc,char** argv){
    if(argc!=5)return 2;
    try{
        std::ifstream cert(argv[3],std::ios::binary);
        fixtureCa.assign(std::istreambuf_iterator<char>(cert),{});
        if(fixtureCa.empty())return 3;
        Request req;
        req.config.mailPreset(L"fixture@gmail.com");
        req.config.smtp=L"127.0.0.1:"+wide(argv[1]);
        req.config.imap=L"127.0.0.1:"+wide(argv[2]);
        req.config.secret=L"abcd efgh ijkl mnop";
        req.messages={{true,L"FIXTURE_MAIL synthetic request"}};
        if(!req.config.validate().empty())return 4;
        Job job;const bool cancel=std::string_view(argv[4])=="cancel";
        std::atomic_bool finished=false;std::thread stopper;
        if(cancel){
            stopper=std::thread([&]{
                using namespace std::chrono_literals;
                auto end=std::chrono::steady_clock::now()+10s;
                while(!finished && job.stage!=Job::Stage::waiting && std::chrono::steady_clock::now()<end)
                    std::this_thread::sleep_for(25ms);
                if(!finished){std::this_thread::sleep_for(150ms);job.cancelled=true;}
            });
        }
        auto response=exchange(req,job);finished=true;
        if(stopper.joinable())stopper.join();
        if(cancel){
            if(!job.cancelled || response.error.empty() || !response.actions.empty()){
                std::cerr<<"Fixture cancel failed: "<<utf8(response.error)<<"\n";return 5;
            }
        }else if(!response.error.empty() || response.reply!=L"Fixture email reply" || !response.actions.empty() || !response.fromMail){
            std::cerr<<"Fixture exchange failed: "<<utf8(response.error)<<" reply="<<utf8(response.reply)<<"\n";return 6;
        }
        std::cout<<"Helly TLS mail fixture "<<argv[4]<<" PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"Fixture exception: "<<e.what()<<"\n";return 7;}
}
