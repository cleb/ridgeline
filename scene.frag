#version 450
layout(location=0) in vec3 p;
layout(location=1) in vec3 n;
layout(location=2) in vec3 albedo;
layout(location=3) flat in float mat;
layout(location=4) in vec3 light;
layout(location=0) out vec4 result;
layout(push_constant) uniform View { mat4 vp; vec4 eye,center,effects,splash; } cam;
layout(binding=0) uniform sampler2DShadow shadowMap;
layout(binding=1) uniform sampler2D pine;
layout(binding=2) uniform sampler2D mirrorMap;
const vec3 sun=normalize(vec3(-.65,.54,-.82));
float hash(vec2 v){
    vec3 q=fract(v.xyx*vec3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 v){
    vec2 i=floor(v),t=fract(v);
    t=t*t*(3.-2.*t);
    return mix(mix(hash(i),hash(i+vec2(1,0)),t.x),mix(hash(i+vec2(0,1)),hash(i+1.),t.x),t.y);
}
float fbm(vec2 v){
    return .52*noise(v)+.26*noise(v*2.1)+.14*noise(v*4.3)+.08*noise(v*8.7);
}
float weather(vec2 p){
    mat2 turn=mat2(.8,.6,-.6,.8);
    vec2 q=turn*p;
    q+=1.7*(vec2(noise(q*.71),noise(q*.83+31.))-.5);
    return .51*noise(q)+.29*noise(turn*q*2.37+9.)+.14*noise(q*5.73)+.06*noise(turn*q*14.1);
}
vec3 sky(vec3 v){
    float h=max(v.y,0.), s=clamp(dot(v,sun),0.,1.);
    vec3 air=mix(vec3(.84,.96,1.06),vec3(.022,.126,.395),1.-exp(-7.4*h));
    vec2 uv=v.xz/(h+.075)*.88+vec2(cam.effects.x*.002,0.);
    float vapor=fbm(uv)+.13*(weather(uv*6.)-.5);
    float cloud=smoothstep(.53,.69,vapor)*smoothstep(.06,.24,h);
    float rim=smoothstep(.01,.13,vapor-fbm(uv+sun.xz*.12));
    vec3 light=mix(vec3(.47,.59,.73),vec3(1.65,1.57,1.42),clamp(rim+.36+h*.42,0.,1.));
    air=mix(air,light,cloud);
    return air+vec3(1,.75,.46)*(.22*pow(s,8.)+1.4*pow(s,120.)+14.*pow(s,3900.));
}
vec3 environment(vec3 r){
    float ridge=.065+.095*fbm(r.xz*6.)+.036*noise(r.xz*86.);
    vec3 land=mix(vec3(.035,.042,.048),vec3(.095,.143,.115),smoothstep(-.45,.03,r.y));
    return mix(land,sky(r),smoothstep(ridge-.035,ridge+.035,r.y));
}
float visibility(vec3 N){
    float edge=max(abs(light.x),abs(light.y));
    if(edge>=1.)return 1.;
    // Cover the depth spread of the full PCF footprint on grazing surfaces.
    float cosine=clamp(dot(N,sun),.12,1.);
    float bias=.00018+.00047*sqrt(1.-cosine*cosine)/cosine;
    vec3 coord=vec3(light.xy*.5+.5,light.z-bias);
    float value=0.;
    for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++)
        value+=texture(shadowMap,coord+vec3(vec2(i,j)/2048.,0));
    return mix(value/9.,1.,smoothstep(.83,1.,edge));
}
float seams(vec2 uv){
    vec2 cell=floor(uv),f=fract(uv);
    float nearest=4.,second=4.;
    for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++){
        vec2 offset=vec2(x,y);
        vec2 delta=offset+.12+.76*vec2(hash(cell+offset),hash(cell+offset+41.))-f;
        float d=dot(delta,delta);
        second=min(second,max(nearest,d));
        nearest=min(nearest,d);
    }
    return sqrt(second)-sqrt(nearest);
}
vec3 reflected(vec3 R,vec2 slope){
    vec4 clip=cam.vp*vec4(p,1);
    vec2 coord=clip.xy/clip.w*.5+.5;
    vec2 shift=vec2(dot(cam.vp[0].xy,slope),dot(cam.vp[2].xy,slope));
    vec3 sampleColor=texture(mirrorMap,clamp(coord+shift,.001,.999)).rgb;
    vec2 border=min(coord,1.-coord);
    return mix(sky(R),sampleColor*sampleColor*4.,smoothstep(0.,.04,min(border.x,border.y)));
}
void main(){
    if(cam.center.w<0. && mat>=0. && (p.y<=.012 || mat==7. || mat==8.))discard;
    if(mat==17.){
        vec2 d=abs(n.xy);
        float ao=(1.-smoothstep(.27,1.,d.x))*(1.-smoothstep(.46,1.,d.y));
        float tire=1.-smoothstep(.03,.28,length((d-vec2(.56,.5))*vec2(1.,1.45)));
        result=vec4(.014,.018,.025,min(.92,ao*.78+tire*.59));
        return;
    }
    if(mat==12.||mat==14.){
        float mask=1.-smoothstep(.12,1.,length(n.xy)+.5*(fbm(n.xy*3.+albedo.z)-.5));
        vec3 tint=mat==12.?mix(vec3(.64,.44,.27),vec3(.89,.74,.56),albedo.y):
                          mix(vec3(.52,.82,.94),vec3(1.),albedo.y);
        result=vec4(tint,mask*albedo.x);
        return;
    }
    vec3 V=normalize(cam.eye.xyz-p);
    float dist=length(cam.eye.xyz-p);
    vec3 c;
    if(mat<0)c=sky(-V);
    else{
        vec3 N=normalize(n);
        if(dot(N,V)<0.)N=-N;
        vec3 base=albedo;
        float sheen=0.;
        if(mat==15.){
            float x=n.x*39.+n.z+n.y*n.y*(1.4*sin(n.z)+.7);
            float seed=hash(vec2(floor(x),floor(n.z*79.)));
            float h=(.42+.58*seed)*smoothstep(0.,.15,min(n.x,1.-n.x));
            float blade=abs(fract(x)-.32-.33*seed);
            if(n.y>=h || blade*h>.39*(h-n.y))discard;
            base*=(.27+1.12*n.y)*(.74+.42*seed);
            base=mix(base,vec3(.093,.14,.042),smoothstep(12.,35.,dist)*.82);
            N=normalize(vec3(.45*sin(n.z+seed*3.),1.,.45*cos(n.z+seed*3.)));
        }
        if(mat==6.){
            vec4 leaf=texture(pine,n.xy);
            if(leaf.a<.32) discard;
            base*=leaf.rgb/max(.32,leaf.a);
            N=normalize(vec3(-V.x,.75,-V.z));
        }
        vec2 uv=p.xz+p.y*vec2(.73,.41);
        float exposure=fbm(uv*.027+13.);
        if(mat==1.){
            vec2 road=albedo.xy;
            float grain=(noise(uv*112.)-.5)*(1.-smoothstep(.006,.035,length(fwidth(uv))));
            float aggregate=weather(uv*.77);
            float age=weather(uv*.038);
            float damage=weather(uv*.27)+.36*(age-.5)+.21*(aggregate-.5);
            float repairs=smoothstep(.71,.76,damage);
            float split=abs(noise(uv*.94+aggregate*.58+.12*noise(uv*14.))-.5);
            float cracks=(1.-smoothstep(.002,.019,split))*smoothstep(.56,.75,damage);
            float wander=.86*(noise(vec2(road.y*.037,4.))-.5);
            float wheel=abs(abs(road.x-wander)-.96);
            float rubber=(1.-smoothstep(.06,.68,wheel))*(.3+.7*age);
            float gravel=smoothstep(4.25,5.7,abs(road.x)+aggregate*.46);
            base=mix(vec3(.046,.054,.066),vec3(.13,.114,.093),gravel);
            base*=.51+.43*age+.44*aggregate+grain*.66;
            base*=1.-repairs*.21-.56*cracks-.29*rubber;
            sheen=.23+.68*rubber+.36*repairs;
            vec2 fleck=(vec2(noise(uv*39.),noise(uv*53.+17.))-.5)*(1.-smoothstep(7.,32.,dist));
            N=normalize(N+vec3(fleck.x,grain,fleck.y)*(.085+.16*gravel));
            float aa=max(.005,fwidth(road.x));
            float line=1.-smoothstep(.074-aa,.074+aa,abs(road.x));
            float dash=abs(fract(road.y/12.-.5)-.5)*12.;
            float fade=max(.04,fwidth(road.y));
            float mark=line*(1.-smoothstep(2.-fade,2.+fade,dash))*(1.-albedo.z);
            base=mix(base,vec3(.68,.65,.56),mark*(.81+.31*grain-.35*cracks));
        }
        if(mat==2.){
            float patches=fbm(uv*.064);
            base=mix(base*vec3(.38,.67,.54),vec3(.192,.191,.066),smoothstep(.32,.92,fbm(uv*.014)));
            float detail=1.-smoothstep(20.,100.,dist);
            base*=.69+patches+detail*(.43*noise(uv*8.)+.33*noise(uv*48.)-.38);
            base*=mix(vec3(.62,.81,.59),vec3(1.32,1.09,.84),exposure);
            float blooms=smoothstep(.64,.8,patches)*smoothstep(.83,.92,noise(uv*14.));
            base+=vec3(.72,.56,.21)*blooms*(1.-smoothstep(25.,80.,dist));
            float rock=weather(uv*.31+vec2(p.y*.26,0.));
            float cliff=smoothstep(.12,.48,1.-N.y+.26*(rock-.5));
            float alpine=smoothstep(60.,155.,p.y+45.*(exposure-.5));
            vec3 stone=mix(vec3(.047,.055,.069),vec3(.31,.28,.25),rock);
            stone*=.59+.7*noise(uv*.064+p.y*.38)+.25*patches;
            base=mix(base,stone,max(cliff,alpine));
            float snow=smoothstep(148.,187.,p.y+67.*(patches-.5)+42.*(rock-.5));
            base=mix(base,vec3(.86,.91,.98),snow*smoothstep(.18,.54,N.y+.28*(rock-.5)));
        }
        float foam=0.;
        if(mat==7.){
            float t=cam.effects.x;
            vec2 q=uv*vec2(.57,1.12);
            q+=vec2(3.,-2.)*exposure;
            vec2 swell=vec2(sin(q.x+q.y+t*1.4)+sin(q.y*2.-t),cos(q.y-q.x*.6+t*1.3));
            vec2 ripples=vec2(fbm(q*3.+vec2(t*.75,t*.31)),fbm(q*4.-vec2(t*.61,t*.54)))-.5;
            vec2 slope=.026*swell+.29*ripples+.032*(noise(q*26.+t)-.5);
            if(cam.splash.z>0.){
                vec2 delta=p.xz-cam.splash.xy;
                float age=cam.splash.z, radius=length(delta);
                float wave=radius-age*4.6+.48*(noise(uv*2.)-.5);
                float fade=exp(-age*.78)*cam.splash.w;
                slope+=delta/max(.1,radius)*sin(wave*6.)*exp(-abs(wave)*.54)*fade;
                foam=fade*(1.5*exp(-abs(wave)*2.3)+exp(-radius*.41))*(.4+noise(uv*9.));
            }
            N=normalize(vec3(slope.x,1.,slope.y));
            float shore=smoothstep(0.,7.,albedo.x+1.4*(noise(uv*.9)-.5));
            float caustic=1.-smoothstep(.0,.12,seams(q*.82+slope));
            base=mix(vec3(.046,.235,.177)*(1.+caustic*.68),vec3(.003,.048,.078),shore);
            base+=vec3(.39,.46,.42)*(1.-smoothstep(.0,.55,albedo.x+noise(uv*3.)*.6-.28));
        }
        if(mat==8.){
            vec2 q=uv+vec2(fbm(uv*1.5),fbm(uv*2.1+17.))*.29;
            float crack=seams(q*.58);
            float fissure=1.-smoothstep(.002,.016,crack);
            float frost=smoothstep(.47,.78,fbm(q*.42)+noise(uv*22.)*.11+.54*(exposure-.5));
            float powder=smoothstep(3.6,6.,abs(albedo.x)+noise(uv*1.7));
            base=mix(vec3(.032,.129,.19),vec3(.41,.72,.83),frost);
            float trapped=1.-smoothstep(.001,.009,seams(q*1.61+4.));
            base+=vec3(.6,.84,.97)*(fissure*.69+powder*.81+.16*exp(-crack*20.)+.24*trapped*frost);
            N=normalize(N+.033*vec3(noise(uv*7.)-.5,0.,noise(uv*8.+19.)-.5));
        }
        if(mat==9.){
            vec2 road=albedo.xy;
            float grain=noise(uv*100.);
            float loose=weather(uv*.39);
            float stones=smoothstep(.71,.93,noise(uv*23.)+.32*(loose-.5));
            float clay=smoothstep(.16,.86,weather(uv*.049)+.47*(loose-.5));
            base=mix(vec3(.086,.034,.014),vec3(.46,.26,.119),clay);
            float drift=3.1*(weather(vec2(road.y*.021,7.))-.5);
            float rut=abs(abs(road.x-drift)-.86)+.23*(loose-.5);
            float wear=(1.-smoothstep(.025,.16+.47*clay,rut))*smoothstep(.42,.73,loose+.16*(grain-.5));
            float grooves=noise(vec2((road.x-drift*.14)*13.,road.y*1.4));
            base*=.52+.44*grain+.37*fbm(uv*.82)+.15*grooves;
            base*=1.-.54*wear;
            sheen=wear*smoothstep(.38,.73,clay);
            base+=vec3(.12,.095,.068)*stones;
            if(albedo.z>0.){
                float edge=smoothstep(.1,1.,albedo.z+.5*(noise(uv*4.)-.5));
                base=mix(base,vec3(.14,.16,.046)*(.55+noise(uv*16.)),edge);
            }
            N=normalize(N+vec3(noise(uv*31.)-.5,0.,grain-.5)*(.25+stones*.45));
        }
        if(mat==13.){
            vec2 tread=albedo.xy;
            float grooves=step(.48,fract(tread.y*8.+abs(tread.x)*.6));
            float edge=smoothstep(.68,1.,abs(tread.x)+noise(uv*45.)*.23);
            base=vec3(.108,.041,.016)*(.41+.47*grooves+.6*noise(uv*87.)+edge);
        }
        if(mat==10.){
            float joints=step(.987,fract((p.x+p.z)*.25))+step(.978,fract(p.y*.67));
            base*=(.35+.46*exposure+.48*fbm(uv*.75)+.27*noise(uv*63.))*(1.-.29*joints);
            base*=.53+.47*smoothstep(0.,1.7,p.y);
        }
        if(mat==11.){
            base*=.42+fbm(uv*.75)+.33*noise(uv*13.);
            base*=.55+.45*smoothstep(.0,.09,seams(uv*1.2));
        }
        if(mat==16.){
            float joint=abs(fract(albedo.y*.5)-.5);
            float paint=smoothstep(.006,.035,joint);
            vec3 pigment=mod(floor(albedo.y*.5+.5),2.)==0. ? vec3(.63,.033,.016) : vec3(.78,.75,.66);
            float chips=smoothstep(.55,.83,noise(uv*23.)+.25*(exposure-.5));
            base=mix(vec3(.115),pigment,paint*(1.-.61*chips))*(.68+.47*noise(uv*7.));
            base*=.76+.24*smoothstep(.0,.13,albedo.x);
        }
        float diffuse=max(0.,dot(N,sun)), shade=visibility(N);
        vec3 ambient=mix(vec3(.105,.091,.083),vec3(.32,.435,.61),N.y*.5+.5);
        float cloudShade=smoothstep(.36,.71,noise((p.xz+cam.effects.x*vec2(.8,.24))*.006));
        vec3 direct=vec3(2.35,2.03,1.6)*shade*mix(.68,1.,cloudShade);
        c=base*(ambient+direct*diffuse);
        vec3 R=reflect(-V,N);
        float fresnel=pow(1.-clamp(dot(V,N),0.,1.),5.);
        if(mat==3.||mat==4.){
            vec3 env=environment(R);
            float gloss=mat==4.?.24:.075;
            c=mix(c,env,mix(gloss,.9,fresnel)*(.5+.5*shade));
            float highlight=max(dot(R,sun),0.);
            c+=direct*(pow(highlight,340.)*4.+pow(highlight,32.)*.13);
        }
        if(mat==1.||mat==9.){
            c+=direct*(.033+.21*fresnel)*pow(max(dot(R,sun),0.),19.);
            c+=vec3(.25,.36,.5)*sheen*(.018+.31*fresnel)*shade;
        }
        if(mat==7.||mat==8.){
            bool water=mat==7.;
            vec3 env=reflected(R,N.xz*(water?.33:.14));
            float gloss=water?.25:.47*(1.-smoothstep(.22,.74,base.b));
            c=mix(c,env,mix(gloss,.95,fresnel));
            c+=direct*pow(max(dot(R,sun),0.),water?360.:125.)*2.8;
            c=mix(c,vec3(1.6,1.9,2.),clamp(foam,0.,1.));
        }
        if(mat==10.)c+=base*vec3(.31,.23,.12)*(.6+.4*cos((p.x+p.z)*.7854))*(1.-shade);
        if(mat==5.)c=base*4.;
        if(mat==6.)c=base*(vec3(.34,.44,.57)+direct*.28)*(.52+.6*n.y);
        float fog=1.-exp(-dist*(cam.eye.w<0.?.000025:.00051)*exp(-max(p.y,0.)*.0025));
        c=mix(c,vec3(.41,.57,.76)+vec3(.43,.25,.14)*pow(max(dot(-V,sun),0.),6.),fog);
    }
    if(cam.center.w<0.){
        result=vec4(sqrt(clamp(c*.25,0.,1.)),1.);
        return;
    }
    vec4 projected=cam.vp*vec4(p,1.);
    vec2 frame=projected.xy/projected.w;
    c*=.84*(1.-.095*dot(frame,frame));
    c=clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.,1.);
    result=vec4(pow(c,vec3(1./2.2)),1.);
}
