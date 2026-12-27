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
    float h=max(v.y,0.), s=max(dot(v,sun),0.);
    vec3 air=mix(vec3(1.12,.93,.76),vec3(.075,.26,.55),pow(h,.42));
    vec2 uv=v.xz/(h+.045)*1.5;
    float cloud=smoothstep(.45,.73,fbm(uv)+.12*noise(uv*18.))*smoothstep(0.,.18,h);
    air=mix(air,vec3(1.45,1.36,1.29)*(.72+.38*cloud),cloud);
    return air+vec3(1,.72,.38)*(.38*pow(s,6.)+1.6*pow(s,100.)+9.*pow(s,2700.));
}
float visibility(vec3 N){
    float edge=max(abs(light.x),abs(light.y));
    if(edge>=1.)return 1.;
    vec3 coord=vec3(light.xy*.5+.5,light.z-.00045-.00125*(1.-max(0.,dot(N,sun))));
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
        if(mat==15.){
            float x=n.x*39.+n.z+n.y*n.y*(1.4*sin(n.z)+.7);
            float seed=hash(vec2(floor(x),floor(n.z*79.)));
            float h=(.42+.58*seed)*smoothstep(0.,.15,min(n.x,1.-n.x));
            float blade=abs(fract(x)-.32-.33*seed);
            if(n.y>=h || blade*h>.39*(h-n.y))discard;
            base*=(.34+1.16*n.y)*(.78+.42*seed);
            N=vec3(0,1,0);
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
            float grain=noise(uv*145.)-.5;
            float aggregate=weather(uv*.77);
            float age=weather(uv*.038);
            float damage=weather(uv*.27)+.36*(age-.5)+.21*(aggregate-.5);
            float repairs=smoothstep(.71,.76,damage);
            float split=abs(noise(uv*.94+aggregate*.58+.12*noise(uv*14.))-.5);
            float cracks=(1.-smoothstep(.002,.019,split))*smoothstep(.56,.75,damage);
            base*=.51+.45*age+.49*aggregate+grain*.57;
            base*=1.-repairs*(.21+.24*age)-.43*cracks;
            N=normalize(N+vec3(.04*grain,0,.023*grain));
        }
        if(mat==2.){
            float patches=fbm(uv*.064);
            base=mix(base*vec3(.47,.71,.49),vec3(.218,.229,.066),smoothstep(.28,.85,fbm(uv*.014)));
            base*=.31+patches+.43*noise(uv*8.)+.33*noise(uv*48.);
            base*=mix(vec3(.62,.81,.59),vec3(1.32,1.09,.84),exposure);
            float blooms=smoothstep(.64,.8,patches)*smoothstep(.83,.92,noise(uv*14.));
            base+=vec3(.72,.56,.21)*blooms*(1.-smoothstep(25.,80.,dist));
            base=mix(base,vec3(.24,.203,.174)*(.32+fbm(uv*.22)),smoothstep(.15,.52,1.-N.y));
            base=mix(base,vec3(.89,.91,.94),smoothstep(154.,207.,p.y+patches*76.)*smoothstep(.5,.86,N.y));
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
            base=mix(vec3(.061,.22,.175),vec3(.008,.063,.083),shore);
            base+=vec3(.39,.46,.42)*(1.-smoothstep(.0,.55,albedo.x+noise(uv*3.)*.6-.28));
        }
        if(mat==8.){
            vec2 q=uv+vec2(fbm(uv*1.5),fbm(uv*2.1+17.))*.29;
            float crack=seams(q*.58);
            float fissure=1.-smoothstep(.002,.016,crack);
            float frost=smoothstep(.47,.78,fbm(q*.42)+noise(uv*22.)*.11+.54*(exposure-.5));
            float powder=smoothstep(3.6,6.,abs(albedo.x)+noise(uv*1.7));
            base=mix(vec3(.032,.129,.19),vec3(.41,.72,.83),frost);
            base+=vec3(.6,.84,.97)*(fissure*.69+powder*.81+.16*exp(-crack*20.));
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
        float diffuse=max(0.,dot(N,sun)), shade=visibility(N);
        vec3 ambient=mix(vec3(.14,.117,.1),vec3(.37,.48,.66),N.y*.5+.5);
        vec3 direct=vec3(2.55,2.13,1.6)*shade;
        c=base*(ambient+direct*diffuse);
        vec3 R=reflect(-V,N);
        float fresnel=pow(1.-clamp(dot(V,N),0.,1.),5.);
        if(mat==3.||mat==4.){
            vec3 env=mix(vec3(.055,.066,.075),sky(R),smoothstep(-.02,.13,R.y));
            c=mix(c,env,mix(mat==4.?.37:.085,.92,fresnel));
            c+=direct*pow(max(dot(R,sun),0.),210.)*3.;
        }
        if(mat==1.)c+=direct*(.028+.23*fresnel)*pow(max(dot(R,sun),0.),18.);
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
        if(mat==6.)c=base*(vec3(.57,.65,.77)+direct*.39);
        float fog=1.-exp(-dist*(cam.eye.w<0.?.000025:.00104));
        c=mix(c,vec3(.77,.83,.91)+vec3(.51,.29,.12)*pow(max(dot(-V,sun),0.),5.),fog);
    }
    if(cam.center.w<0.){
        result=vec4(sqrt(clamp(c*.25,0.,1.)),1.);
        return;
    }
    c*=.84;
    c=clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.,1.);
    result=vec4(pow(c,vec3(1./2.2)),1.);
}
