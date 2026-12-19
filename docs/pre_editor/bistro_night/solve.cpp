#include "reflection.h"
#include "importance.h"
#include "landmarks.h"
#include "probe_contact.h"
#include "proximity.h"
#include "visibility_study.h"
#include "aperture_study.h"
#include "convergence.h"
int main(int argc,char** argv) try {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    check(argc>=6,"arguments");
    fs::path lab=argv[1];
    room(4);
    std::string action=argv[3];
    World w(lab,argv[2],action=="locate");
    if(action=="locate"){locate(w,lab/argv[4]/"route.txt");return 0;}
    const float rate=std::stof(argv[4]),quality=std::stof(argv[5]);
    if(action=="convergence"){
        check(argc==9,"convergence arguments");
        convergence(w,lab,argv[6],argv[7],argv[8]);
        return 0;
    }
    if(action=="apertures"){
        Grid test;test.make(w,1.f,true,read<float>(lab/argv[6]/"spacing.bin"),true);
        test.refine(w,lab/argv[7],true);
        apertureStudy(w,test,quality);return 0;
    }
    if(action=="directions"){
        Grid test;test.make(w,1.f,true,read<float>(lab/argv[6]/"spacing.bin"));
        directions(w,test,quality);return 0;
    }
    if(action=="proximity"){
        Grid survey;survey.make(w,1.f,true,read<float>(lab/argv[6]/"spacing.bin"));
        proximity(w,survey,lab/argv[7],rate,quality);return 0;
    }
    if(action=="truth"){truth(w,lab/argv[6],rate,quality);return 0;}
    if(action=="resample"){resample(w,argc>7?lab/argv[7]:fs::path{},lab/argv[6],rate,quality,argc>8?lab/argv[8]:fs::path{});return 0;}
    if(action=="bvh"){ Hierarchy{}.build(w);return 0; }
    if(action=="contacts"){contacts(w,rate,quality);return 0;}
    Grid grid;
    const int param=action=="solve"?8:action=="radiance"?7:action=="trial"?6:argc;
    auto spacing=param<argc?read<float>(lab/argv[param]/"spacing.bin"):std::vector<float>{};
    grid.make(w,rate,action=="trial",spacing);
    if(argc>param+1)grid.refine(w,lab/argv[param+1]);
    if(action=="guide"){guidance(w,grid,lab/argv[6]);return 0;}
    if(action=="radiance"){outgoing(w,grid,lab/argv[6]);return 0;}
    if(action=="solve"){
        check(argc>=8 && argc<=10,"solve parameters");
        if(!grid.refinement.empty())write("refinement.bin",grid.refinement);
        buildLighting(w,grid,quality,std::stoi(argv[6]),std::stoi(argv[7]));
        return 0;
    }
    const auto size=grid.sites.size();
    uint64_t rays=0,seen=0;
    double sum=0;
    double t=elapsed();
    #pragma omp parallel for schedule(dynamic,128) reduction(+:rays,seen,sum)
    for(int i=0;i<int(size);i++){
        const auto& site=grid.sites[i];
        uint side=w.side[site.tri&0x7fffffffu]+(site.tri>>31);
        auto d=direct(w,site,grid.normals[side],quality,[](uint,vec3,vec3){});
        rays+=d.rays; seen+=d.seen; sum+=Y(d.color);
    }
    printf("%.2f seconds %.2f direct %.2f Mray/s %.4f rays/site %.4f seen/site %.8f mean Q\n",
        elapsed(),elapsed()-t,rays/(elapsed()-t)/1.e6,double(rays)/size,double(seen)/size,sum/size);
    return 0;
} catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
