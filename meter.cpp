// Test only. Read the Windows peak meter for the requested process, without recording sound.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <cstdio>
#include <cstdlib>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
int main(int argc,char** argv) {
    if(argc!=2 || FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 2;
    DWORD target=std::strtoul(argv[1],nullptr,10);
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices))) ||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&device)) ||
       FAILED(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,(void**)manager.GetAddressOf())) ||
       FAILED(manager->GetSessionEnumerator(&sessions))) return 3;
    int count=0;
    sessions->GetCount(&count);
    for(int i=0;i<count;i++) {
        ComPtr<IAudioSessionControl> c;
        ComPtr<IAudioSessionControl2> c2;
        ComPtr<IAudioMeterInformation> meter;
        DWORD pid=0;
        if(FAILED(sessions->GetSession(i,&c)) || FAILED(c.As(&c2)) ||
           FAILED(c2->GetProcessId(&pid)) || pid!=target || FAILED(c.As(&meter))) continue;
        float peak=0, v=0;
        int hits=0;
        for(int j=0;j<100;j++) {
            if(SUCCEEDED(meter->GetPeakValue(&v)) && v>0) { ++hits; if(v>peak) peak=v; }
            Sleep(20);
        }
        std::printf("Chimera PID %lu Windows audio peak %.6f, active %d/100\n",pid,peak,hits);
        if(hits) return 0;
    }
    return 1;
}
