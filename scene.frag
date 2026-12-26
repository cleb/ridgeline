#version 450
layout(location=0) in vec3 p;
layout(location=1) in vec3 n;
layout(location=2) in vec3 albedo;
layout(location=3) flat in float mat;
layout(location=4) in vec3 light;
layout(location=0) out vec4 result;
layout(push_constant) uniform View { mat4 vp; vec4 eye,center; } cam;
layout(binding=0) uniform sampler2DShadow shadowMap;
layout(binding=1) uniform sampler2D pine;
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
void main(){
    vec3 V=normalize(cam.eye.xyz-p);
    float dist=length(cam.eye.xyz-p);
    vec3 c;
    if(mat<0)c=sky(-V);
    else{
        vec3 N=normalize(n);
        if(dot(N,V)<0.)N=-N;
        vec3 base=albedo;
        if(mat==6.){
            vec4 leaf=texture(pine,n.xy);
            if(leaf.a<.32) discard;
            base*=leaf.rgb/max(.32,leaf.a);
            N=normalize(vec3(-V.x,.75,-V.z));
        }
        vec2 uv=p.xz+p.y*vec2(.73,.41);
        if(mat==1.){
            float grain=noise(uv*145.)-.5;
            base*=.73+.46*fbm(uv*.6)+grain*.57;
            N=normalize(N+vec3(.04*grain,0,.023*grain));
        }
        if(mat==2.){
            float patches=fbm(uv*.064);
            base*=.45+patches+.45*noise(uv*8.);
            base=mix(base,vec3(.24,.203,.174)*(.32+fbm(uv*.22)),smoothstep(.15,.52,1.-N.y));
            base=mix(base,vec3(.89,.91,.94),smoothstep(154.,207.,p.y+patches*76.)*smoothstep(.5,.86,N.y));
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
        if(mat==5.)c=base*4.;
        if(mat==6.)c=base*(vec3(.57,.65,.77)+direct*.39);
        float fog=1.-exp(-dist*(cam.eye.w<0.?.00012:.00104));
        c=mix(c,vec3(.77,.83,.91)+vec3(.51,.29,.12)*pow(max(dot(-V,sun),0.),5.),fog);
    }
    c*=.84;
    c=clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.,1.);
    result=vec4(pow(c,vec3(1./2.2)),1.);
}
