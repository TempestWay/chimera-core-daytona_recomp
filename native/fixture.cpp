#include <rex/runtime.h>
#include <rex/memory.h>
#include <rex/kernel/init.h>
#include <cstdio>
// Build-time fixture only. Tool mode loads the image without starting a title thread.
int main(int argc,char** argv){
 if(argc!=3)return 1;
 rex::Runtime rt(argv[1]);
 if(rt.Setup(rex::RuntimeConfig{.kernel_init=rex::kernel::InitializeKernel,.tool_mode=true}))return 2;
 if(rt.LoadXexImage("game:\\default.xex"))return 3;
 auto f=fopen("boot.img","wb");
 if(!f)return 4;
 auto p=rt.memory()->virtual_membase()+0x82000000;
 for(unsigned i=0;i<0x1460000;i+=4096) if(fwrite(p+i,4096,1,f)!=1)return 5;
 auto x=fopen(argv[2],"rb");
 unsigned char header[16384];
 if(!x || fread(header,sizeof header,1,x)!=1)return 6;
 fclose(x);
 if(fwrite(header,sizeof header,1,f)!=1)return 7;
 return fclose(f);
}
