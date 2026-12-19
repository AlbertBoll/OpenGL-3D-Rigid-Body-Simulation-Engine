"""Matched direct-diffuse models, using the same authored base and perceptual roughness.
The Falcor-style additive model here is a reference comparison, not a material override."""
from variant import *
def study(probe):
    prefix='''    float normalCosine=clamp(dot(s.N,s.V),0.,1.);
    float rough=sqrt(sqrt(s.alphaSquared));
    float halfDot=clamp(dot(s.V,H),0.,1.);
    float retro=2.*halfDot*halfDot*rough;
    float grazing=BIAS+retro;
    float fi=1.-max(0.,nl),fo=1.-normalCosine;
    float scatter=(1.+(grazing-1.)*fi*fi*fi*fi*fi)*(1.+(grazing-1.)*fo*fo*fo*fo*fo);
    vec3 flux=NORM*s.diffuse*(mean*omega*scatter);'''
    old='    vec3 flux=(1.-F)*s.diffuse*(mean*omega);'
    variants(probe,{k:[(old,prefix.replace('BIAS',bias).replace('NORM',weight))]
        for k,bias,weight in [('burley','.5','(1.-F)'),('disney','.5','1.'),('frost','.5*rough','mix(1.,1./1.51,rough)')]})
if __name__=='__main__':study(sys.argv[1])
