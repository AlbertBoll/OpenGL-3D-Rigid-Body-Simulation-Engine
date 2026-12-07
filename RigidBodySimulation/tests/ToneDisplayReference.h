#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace Rbs::ToneReference
{
    // Double-precision analytical specification, KhronosGroup/ToneMapping 180b1a7b.
    inline glm::ivec3 Display(glm::dvec3 scene, double exposure, double preview, bool simulateSdr,bool raw=false)
    {
        scene=glm::max(scene,glm::dvec3(0));
        if(simulateSdr)scene=glm::min(scene,glm::dvec3(1));
        const auto input=scene*std::exp2(exposure+preview);
        const double x=std::min({input.r,input.g,input.b});
        glm::dvec3 out=input-(x<=.08?x-x*x/.16:.04);
        const double peak=std::max({out.r,out.g,out.b});
        if(peak>.76){
            const double shoulder=1.-.24*.24/(peak+1.-2.*.76);
            const double weight=1./(1.+.15*(peak-shoulder));
            out=out*(shoulder*weight/peak)+glm::dvec3(shoulder*(1.-weight));
        }
        if(raw)out=glm::clamp(input,glm::dvec3(0),glm::dvec3(1));
        glm::ivec3 encoded;
        for(int i=0;i<3;++i){
            const double v=out[i];
            encoded[i]=int(std::lround(255.*(v<=.0031308?12.92*v:1.055*std::pow(v,1./2.4)-.055)));
        }
        return encoded;
    }

    // For the Bloom energy measurement, select exposures below highlight compression.
    // The smallest channel there is x²/0.16 up to 0.04, then x - 0.04.
    inline glm::dvec3 RecoverLowRange(glm::ivec3 codes,double gain)
    {
        glm::dvec3 rgb;
        for(int i=0;i<3;++i){
            double v=codes[i]/255.;
            rgb[i]=v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);
        }
        const double m=std::min({rgb.r,rgb.g,rgb.b});
        const double offset=m<=.04?std::sqrt(.16*m)-m:.04;
        return (rgb+offset)/gain;
    }
}
