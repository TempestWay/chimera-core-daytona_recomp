// One DPAPI-protected Chimera state for this user's XBLA World package.
// The fixed race copy binds the external restore to the exact miniBox data.
#include <dpapi.h>
#include <mutex>
#include <condition_variable>
#include <chrono>
namespace {
constexpr size_t raceSize=73776+252*68;
constexpr DWORD maxState=128*1024*1024;
struct Blob {
    DATA_BLOB bytes{};
    ~Blob(){LocalFree(bytes.pbData);}
};
struct DiskSlot {
    std::vector<uint8_t> data;
    fs::path file;
    bool imported=false;
    static constexpr uint32_t header[4]={0x58425444,0x58410B1D,0x414da0c9,2};
    static constexpr size_t prefix=sizeof header+raceSize;
    bool save(const uint8_t* bytes,uint64_t n,const uint8_t* race){
        if(!bytes || !n || n>maxState || !race)return false;
        std::vector<uint8_t> next(prefix+n);
        memcpy(next.data(),header,sizeof header);
        memcpy(next.data()+sizeof header,race,raceSize);
        memcpy(next.data()+prefix,bytes,n);
        DATA_BLOB raw{DWORD(next.size()),next.data()};
        Blob out;
        if(!CryptProtectData(&raw,L"Daytona USA 414da0c9",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.bytes))return false;
        fs::path tmp=file;tmp+=L".tmp";
        std::ofstream stream(tmp,std::ios::binary|std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(out.bytes.pbData),out.bytes.cbData);
        stream.close();
        if(!stream || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
        data.swap(next);imported=false;
        return true;
    }
    int read(){
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if(!in)return 0;
        auto n=std::streamoff(in.tellg());
        if(n<=0 || n>maxState+1024*1024)return 0;
        std::vector<uint8_t> cipher(static_cast<size_t>(n));
        in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(cipher.data()),n))return 0;
        DATA_BLOB enc{DWORD(n),cipher.data()};
        Blob out;
        if(!CryptUnprotectData(&enc,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.bytes))return 0;
        if(out.bytes.cbData<=prefix || out.bytes.cbData>prefix+maxState ||
            memcmp(out.bytes.pbData,header,sizeof header)!=0)return 0;
        data.assign(out.bytes.pbData,out.bytes.pbData+out.bytes.cbData);
        return int(data.size()-prefix);
    }
};
// Private lifetime storage: the game threads never access a mapping shared
// with another process. Only a verified file can authorize a cross-boot copy.
struct Local {
    std::mutex clock;
    std::condition_variable ready;
    bool parked=false;
    int command=0;
    alignas(16) uint8_t av[954436]{},pad[32]{},race[raceSize]{},load[raceSize]{},sync[16]{},request[4]{};
    bool pending=false;
    uint8_t expected[raceSize]{};
};
Local& local(){static auto* p=new Local;return *p;}
}
extern "C" void* daytona_local(const wchar_t* name){
    Local& a=local();
    if(!wcscmp(name,L"DaytonaChimera12AV"))return a.av;
    if(!wcscmp(name,L"DaytonaChimera12Pad"))return a.pad;
    if(!wcscmp(name,L"DaytonaChimera12Race"))return a.race;
    if(!wcscmp(name,L"DaytonaChimera12Load"))return a.load;
    if(!wcscmp(name,L"DaytonaChimera12Sync"))return a.sync;
    if(!wcscmp(name,L"DaytonaChimera12Request"))return a.request;
    return nullptr;
}
extern "C" bool daytona_import(const void* p,unsigned long long n){
    Local& a=local();
    std::lock_guard guard(a.clock);
    bool ok=a.pending && n==raceSize && !memcmp(p,a.expected,raceSize);
    a.pending=false;
    return ok;
}
extern "C" bool daytona_wait(){
    auto& a=local();
    std::unique_lock hold(a.clock);
    a.parked=true;
    a.ready.notify_all();
    a.ready.wait(hold,[&]{return a.command!=0;});
    bool restore=a.command==2;
    a.command=0;
    return restore;
}
