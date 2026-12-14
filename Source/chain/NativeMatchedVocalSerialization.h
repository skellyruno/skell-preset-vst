#pragma once
#include <JuceHeader.h>
#include "NativeMatchedVocalDSP.h"
#include <optional>
#include <cstring>
#include <cstdint>
#include <type_traits>
namespace skellpreset::nativeMatch {
namespace jsonDetail {
inline bool bounded(const juce::String& text){
    if(text.isEmpty()||text.getNumBytesAsUTF8()>1100000)return false;
    int depth=0;bool quote=false,escape=false;
    for(auto c:text){if(quote){if(escape)escape=false;else if(c=='\\')escape=true;else if(c=='"')quote=false;}else if(c=='"')quote=true;else if(c=='{'||c=='['){if(++depth>16)return false;}else if(c=='}'||c==']'){if(--depth<0)return false;}}
    return depth==0&&!quote;
}
inline bool number(const juce::var& v,double& out){if(!v.isInt()&&!v.isInt64()&&!v.isDouble())return false;out=double(v);return std::isfinite(out);}
inline bool field(const juce::var& v,const char* key,double& out){return number(v.getProperty(key,{}),out);}
inline bool optional(const juce::var& v,const char* key,double& out){return !v.hasProperty(key)||field(v,key,out);}
template<class T,std::size_t N>bool array(const juce::var& value,std::array<T,N>& out){const auto* a=value.getArray();if(!a||a->size()!=int(N))return false;for(std::size_t k=0;k<N;++k){double x;if(!number(a->getReference(int(k)),x))return false;if constexpr(std::is_integral_v<T>){if(x!=std::floor(x)||x<-100000||x>100000)return false;}out[k]=T(x);}return true;}
inline bool bells(const juce::var& value,std::array<skellcore::matched::Bell,8>& out,int& count){const auto* a=value.getArray();if(!a||a->size()>8)return false;count=a->size();for(int k=0;k<count;++k){std::array<double,3> row{};if(!array(a->getReference(k),row))return false;out[k]={row[0],row[1],row[2]};}return true;}
inline bool historicalFinish(const juce::var& f,skellcore::matched::HistoricalFinishSettings& fs){
    if(!f.isObject())return false;
    fs.enabled=true;const auto post=f.getProperty("post_enabled",{});if(!post.isBool())return false;fs.postEnabled=bool(post);
    auto readEq=[](const juce::var& value,std::vector<float>& out){const auto* a=value.getArray();if(!a||a->size()>513)return false;out.resize(std::size_t(a->size()));for(int i=0;i<a->size();++i){double x=0;if(!number(a->getReference(i),x)||x<-8||x>8)return false;out[std::size_t(i)]=float(x);}return true;};
    return readEq(f.getProperty("pre_eq",{}),fs.preEq)&&readEq(f.getProperty("post_eq",{}),fs.postEq)&&array(f.getProperty("weights",{}),fs.weights)&&field(f,"strength",fs.strength)&&field(f,"side_db",fs.sideDb)&&field(f,"clip",fs.clip)&&field(f,"output_db",fs.outputDb)&&field(f,"limit_db",fs.limitDb)&&field(f,"release_ms",fs.releaseMs);
}
inline bool historicalWet(const juce::var& v,skellcore::matched::HistoricalWetSettings& w){
    if(!v.isObject())return false;
    w.enabled=true;
    if(!array(v.getProperty("dynamics",{}),w.dynamics)||!field(v,"trim_db",w.trimDb)||!field(v,"ceiling_db",w.ceilingDb)||!field(v,"side_db",w.sideDb)||!field(v,"serial_trim_db",w.serialTrimDb)||!field(v,"echo_trim_db",w.echoTrimDb))return false;
    const auto eqValue=v.getProperty("eq",{});const auto* eq=eqValue.getArray();if(!eq||eq->size()>513)return false;
    for(const auto& item:*eq){double x;if(!number(item,x)||x<-8||x>8)return false;w.eq.push_back(float(x));}
    const auto legacy=v.getProperty("legacy",true);if(!legacy.isBool())return false;w.legacy=bool(legacy);
    if(v.hasProperty("modulation")){
        const auto m=v.getProperty("modulation",{});double frames=0;w.modulation=true;
        if(v.hasProperty("serial")||!m.isObject()||!array(m.getProperty("raw",{}),w.raw)||!field(m,"preroll_frames",frames)||frames!=std::floor(frames)||frames<0||frames>8*44100||!field(m,"wet",w.wetMix))return false;
        w.prerollFrames=int(frames);
    }else{
    const auto r=v.getProperty("serial",{});double n=0,lead=0;
    if(!r.isObject()||!field(r,"taps",n)||n!=std::floor(n)||n<1||n>16512||!field(r,"lead",lead)||lead!=std::floor(lead)||lead<0||lead>128)return false;
    w.serial.kind=0;w.serial.lead=int(lead);
    const std::size_t bytes=std::size_t(n)*16;const auto encoded=r.getProperty("coefficients_f32le",{});if(!encoded.isString())return false;
    const auto str=encoded.toString();if(str.length()!=int(4*((bytes+2)/3)))return false;
    juce::MemoryOutputStream buf;if(!juce::Base64::convertFromBase64(buf,str)||buf.getDataSize()!=bytes||juce::Base64::toBase64(buf.getData(),bytes)!=str)return false;
    const auto* data=static_cast<const unsigned char*>(buf.getData());w.serial.taps.resize(bytes/4);
    for(std::size_t i=0;i<w.serial.taps.size();++i){std::uint32_t bits=std::uint32_t(data[4*i])|(std::uint32_t(data[4*i+1])<<8)|(std::uint32_t(data[4*i+2])<<16)|(std::uint32_t(data[4*i+3])<<24);std::memcpy(&w.serial.taps[i],&bits,4);}
    }
    if(v.hasProperty("echo")){
        const auto e=v.getProperty("echo",{});double rate=0;
        if(!e.isObject()||!field(e,"rate",rate)||rate!=std::floor(rate)||rate<32000||rate>192000)return false;
        w.echo.rate=int(rate);const auto l=e.getProperty("lags",{}),m=e.getProperty("matrix",{});const auto* lags=l.getArray();const auto* matrix=m.getArray();
        if(!lags||lags->size()<1||lags->size()>6||!matrix||matrix->size()!=4*lags->size())return false;
        w.echo.count=std::size_t(lags->size());for(std::size_t k=0;k<w.echo.count;++k){double lag;if(!number(lags->getReference(int(k)),lag)||lag!=std::floor(lag)||lag<0||lag>2.2*rate)return false;w.echo.lags[k]=int(lag);}
        for(std::size_t k=0;k<4*w.echo.count;++k)if(!array(matrix->getReference(int(k)),w.echo.matrix[k]))return false;
    }
    return skellcore::matched::validHistoricalWet(w);
}
inline bool cascadeNodes(const juce::var& v,std::vector<skellcore::matched::HistoricalNodeSettings>& nodes,bool allowSpectral,bool allowTail=false){
    using namespace skellcore::matched;
    const auto* a=v.getArray();if(!a||a->size()<1||a->size()>12)return false;
    nodes.resize(std::size_t(a->size()));
    auto vec=[](const juce::var& value,std::vector<double>& out){const auto* arr=value.getArray();if(!arr||arr->size()<2||arr->size()>8)return false;out.resize(std::size_t(arr->size()));for(int k=0;k<arr->size();++k)if(!number(arr->getReference(k),out[std::size_t(k)]))return false;return true;};
    for(int i=0;i<a->size();++i){const auto j=a->getReference(i);auto& n=nodes[std::size_t(i)];double ia=0,ib=0;
        if(!j.isObject()||!field(j,"a",ia)||ia!=std::floor(ia)||ia<0||ia>i||!optional(j,"b",ib)||ib!=std::floor(ib)||ib<0||ib>i||!field(j,"trim_db",n.trimDb)||!field(j,"limit_db",n.limitDb))return false;
        n.a=int(ia);n.b=int(ib);const auto kind=j.getProperty("kind",{}).toString();
        if(kind=="correction"){n.kind=HistoricalNodeKind::correction;if(!historicalFinish(j.getProperty("finish",{}),n.correction))return false;}
        else if(kind=="curve"){n.kind=HistoricalNodeKind::curve;if(!field(j,"ms",n.ms)||!vec(j.getProperty("knots",{}),n.knots)||!vec(j.getProperty("values",{}),n.values)||!array(j.getProperty("eq",{}),n.eq)||!field(j,"side_db",n.sideDb)||!field(j,"threshold",n.threshold)||!field(j,"ratio",n.ratio))return false;}
        else if(kind=="envelope"){n.kind=HistoricalNodeKind::envelope;if(!array(j.getProperty("weights",{}),n.weights)||!field(j,"strength",n.strength)||!field(j,"smooth_ms",n.smoothMs)||!array(j.getProperty("eq",{}),n.eq)||!field(j,"side_db",n.sideDb)||!field(j,"threshold",n.threshold)||!field(j,"slope",n.slope))return false;}
        else if(kind=="blend"||kind=="preserve"){n.kind=kind=="blend"?HistoricalNodeKind::blend:HistoricalNodeKind::preserve;if(!field(j,"mix",n.mix)||!field(j,"guard",n.guard)||!field(j,"threshold",n.threshold)||!optional(j,"align_db",n.alignDb)||!optional(j,"expansion",n.expansion))return false;}
        else if(kind=="band"){
            n.kind=HistoricalNodeKind::band;auto& cfg=n.band;const auto ms=j.getProperty("mid_side",{});if(!ms.isBool())return false;cfg.midSide=bool(ms);
            if(!field(j,"strength",cfg.strength)||!field(j,"smooth_ms",cfg.smoothMs)||!optional(j,"ms",cfg.ms)||!optional(j,"side_strength",cfg.sideStrength)||!optional(j,"side_db",cfg.sideDb)||!optional(j,"threshold",cfg.threshold)||!optional(j,"slope",cfg.slope))return false;
            const auto co=j.getProperty("coefficients",{});const auto* arr=co.getArray();if(!arr||arr->size()!=(cfg.midSide?5:4))return false;
            for(int z=0;z<arr->size();++z){if(cfg.midSide){const auto* ch=arr->getReference(z).getArray();if(!ch||ch->size()!=2)return false;for(int k=0;k<2;++k)if(!array(ch->getReference(k),cfg.stereo[std::size_t(z)][k]))return false;}else if(!array(arr->getReference(z),cfg.linked[std::size_t(z)]))return false;}
        }
        else if(kind=="spectral"){
            if(!allowSpectral)return false;
            n.kind=HistoricalNodeKind::spectral;auto& cfg=n.spectral;cfg.enabled=true;
            if(!field(j,"strength",cfg.strength)||!field(j,"side_strength",cfg.sideStrength)||!field(j,"spectral_limit_db",cfg.limitDb))return false;
            const auto co=j.getProperty("coefficients",{});const auto* channels=co.getArray();if(!channels||channels->size()!=2)return false;
            for(int ch=0;ch<2;++ch){const auto* bands=channels->getReference(ch).getArray();if(!bands||bands->size()!=11)return false;for(int b=0;b<11;++b)if(!array(bands->getReference(b),cfg.coefficients[std::size_t(ch)][std::size_t(b)]))return false;}
        }
        else if(kind=="echo_tail"){
            if(!allowTail||!optional(j,"duck",n.duck)||!optional(j,"duck_threshold",n.duckThreshold)||!optional(j,"duck_release",n.duckRelease))return false;
            n.kind=HistoricalNodeKind::echoTail;
            const auto la=j.getProperty("lags",{}),co=j.getProperty("matrix",{});
            const auto* lags=la.getArray();const auto* mat=co.getArray();
            if(!lags||!mat||lags->size()<1||lags->size()>6||mat->size()!=lags->size()*4)return false;
            n.echo.count=std::size_t(lags->size());
            for(int k=0;k<lags->size();++k){double lag;if(!number(lags->getReference(k),lag)||lag!=std::floor(lag)||lag<0||lag>97020)return false;n.echo.lags[std::size_t(k)]=int(lag);}
            for(int k=0;k<mat->size();++k)if(!array(mat->getReference(k),n.echo.matrix[std::size_t(k)]))return false;
        }
        else if(kind=="gain")n.kind=HistoricalNodeKind::gain;else return false;
    }
    return true;
}

}
inline std::optional<State> decode(int type,const juce::String& text){
    using namespace jsonDetail;if(type!=59||!bounded(text))return {};
    const auto root=juce::JSON::parse(text);if(!root.isObject())return {};
    const auto schema=root.getProperty("schema",{}).toString();
    if(root.getProperty("recipe",{}).hasProperty("peak_projection_db")&&schema!="skell.native-vocal-cascade.v6")return {};
    if(schema=="skell.native-vocal-model.v1"||schema=="skell.native-vocal-model.v2"||schema=="skell.native-vocal-cascade.v1"||schema=="skell.native-vocal-cascade.v2"||schema=="skell.native-vocal-cascade.v3"||schema=="skell.native-vocal-cascade.v4"||schema=="skell.native-vocal-cascade.v6"){
        const bool tail=schema=="skell.native-vocal-cascade.v4";const bool projected=schema=="skell.native-vocal-cascade.v6";const bool spectral=tail||projected||schema=="skell.native-vocal-cascade.v3";const bool wet=schema=="skell.native-vocal-cascade.v2";const bool cascade=spectral||wet||schema=="skell.native-vocal-cascade.v1";
        const auto whole=root.getProperty("recipe",{});
        // Reject unsupported wet/serial fields rather than silently degrading a v6 recipe.
        if(projected){const auto* obj=whole.getDynamicObject();if(!obj)return {};const auto& props=obj->getProperties();for(int propIndex=0;propIndex<props.size();++propIndex){const auto key=props.getName(propIndex);if(key!=juce::Identifier("root")&&key!=juce::Identifier("nodes")&&key!=juce::Identifier("peak_projection_db"))return {};}}
        const auto r=cascade?whole.getProperty("root",{}):whole;if(!r.isObject())return {};
        double k=0,lead=0,n=0,rate=0;
        if(!field(r,"kind",k)||k!=std::floor(k)||k<0||k>(cascade?4:2)||!field(r,"lead",lead)||lead!=std::floor(lead)||lead<0||lead>128||!field(r,"taps",n)||n!=std::floor(n)||n<1||n>16512||!field(r,"rate",rate)||rate!=44100)return {};
        auto model=std::make_shared<skellcore::matched::HistoricalModelSettings>();model->kind=int(k);model->lead=int(lead);
        if(!field(r,"output_db",model->outputDb)||!field(r,"side_db",model->sideDb)||!field(r,"slope",model->slope)||!field(r,"threshold",model->threshold)||!optional(r,"limit_db",model->limitDb)||!optional(r,"release_ms",model->releaseMs))return {};
        const auto encoded=r.getProperty("coefficients_f32le",{});if(!encoded.isString())return {};
        const std::size_t bytes=std::size_t(n)*std::size_t(2*model->basisCount())*4;
        const auto str=encoded.toString();if(str.length()!=int(4*((bytes+2)/3)))return {};
        juce::MemoryOutputStream buffer;if(!juce::Base64::convertFromBase64(buffer,str)||buffer.getDataSize()!=bytes||juce::Base64::toBase64(buffer.getData(),bytes)!=str)return {};
        const auto* data=static_cast<const unsigned char*>(buffer.getData());model->taps.resize(bytes/4);
        for(std::size_t i=0;i<model->taps.size();++i){std::uint32_t v=std::uint32_t(data[4*i])|(std::uint32_t(data[4*i+1])<<8)|(std::uint32_t(data[4*i+2])<<16)|(std::uint32_t(data[4*i+3])<<24);std::memcpy(&model->taps[i],&v,4);}
        if(schema=="skell.native-vocal-model.v2"||cascade){
            if(!historicalFinish(r.getProperty("finish",{}),model->finish))return {};
        }else if(r.hasProperty("finish"))return {};
        State state;
        if(cascade){auto graph=std::make_shared<skellcore::matched::HistoricalCascadeSettings>();graph->root=std::move(*model);
            if(projected&&(!field(whole,"peak_projection_db",graph->projectionDb)||!skellcore::matched::in(graph->projectionDb,-6.,-1.)))return {};
            if(wet?!historicalWet(whole.getProperty("wet",{}),graph->wet):whole.hasProperty("wet"))return {};const bool hasPost=whole.hasProperty("post_wet");
            if(hasPost&&(!tail||!historicalWet(whole.getProperty("post_wet",{}),graph->postWet)||!graph->postWet.modulation||graph->postWet.echo.count!=0))return {};
            if(!cascadeNodes(whole.getProperty("nodes",{}),graph->nodes,spectral,tail))return {};
            if(tail&&!hasPost&&std::none_of(graph->nodes.begin(),graph->nodes.end(),[](const auto& n){
                return n.kind==skellcore::matched::HistoricalNodeKind::echoTail;
            }))return {};
            state.cascade=std::move(graph);}else state.historical=std::move(model);
        state.json=text.toStdString();std::string error;if(!validate(state,error))return {};return state;
    }
    if(text.getNumBytesAsUTF8()>24000)return {};
    if(schema!="skell.native-vocal-style.v1"&&schema!="skell.native-vocal-style.v2"&&schema!="skell.native-vocal-style.v3")return {};
    const auto r=root.getProperty("recipe",{}),d=r.getProperty("direct",{});if(!r.isObject()||!d.isObject())return {};
    State state;state.json=text.toStdString();auto& s=state.settings;auto& ds=s.direct;
    if(!optional(d,"highpass_hz",ds.highpassHz)||!field(d,"input_db",ds.inputDb)||!optional(d,"pre_comp_db",ds.preCompDb)||!field(d,"deess",ds.deess)||!field(d,"drive",ds.drive)||!bells(d.getProperty("bells",{}),ds.bells,ds.bellCount))return {};
    if(d.hasProperty("post_bells")&&!bells(d.getProperty("post_bells",{}),ds.post,ds.postCount))return {};
    const auto compValue=d.getProperty("compressor",{});const auto* comp=compValue.getArray();
    if(!comp||(comp->size()!=4&&comp->size()!=8))return {};
    std::array<double,8> cv{{2,80,-18,0,6,0,1,1}};for(int k=0;k<comp->size();++k)if(!number(comp->getReference(k),cv[k]))return {};
    ds.compressor={cv[0],cv[1],cv[2],cv[3],cv[4],cv[5],cv[6],cv[7]};
    if(!array(r.getProperty("flangus",{}),s.modulation)||!array(r.getProperty("room_controls",{}),s.room))return {};
    const auto sosValue=r.getProperty("send_sos",{});const auto* sos=sosValue.getArray();if(!sos||sos->size()!=2)return {};for(int k=0;k<2;++k)if(!array(sos->getReference(k),s.sendSos[k]))return {};
    if(!field(r,"delay_s",s.delaySeconds)||!field(r,"feedback",s.feedback)||!field(r,"offset_ms",s.offsetMs)||!field(r,"delay_mod",s.delayMod)||!field(r,"send_high_hz",s.sendHighHz)||!field(r,"duck_depth",s.duckDepth)||!field(r,"duck_release_ms",s.duckReleaseMs)||!field(r,"motion_mix",s.motionMix)||!field(r,"echo_mix",s.echoMix)||!field(r,"room_mix",s.roomMix)||!optional(r,"wet_width",s.wetWidth)||!field(r,"output_db",s.outputDb))return {};
    if(r.hasProperty("direct_model")){
        const auto m=r.getProperty("direct_model",{}),model=m.getProperty("recipe",{});auto& b=ds.band;b.enabled=true;
        const auto edgesValue=model.getProperty("edges",{});const auto* edges=edgesValue.getArray();if(!edges||edges->size()<1||edges->size()>8)return {};b.edgeCount=edges->size();
        for(int k=0;k<b.edgeCount;++k){double x;if(!number(edges->getReference(k),x)||x!=std::floor(x)||x<40||x>18000)return {};b.edges[k]=int(x);}
        if(!field(model,"scale",b.scale)||!field(m,"strength",b.strength))return {};
        const auto weightsValue=model.getProperty("weights",{});const auto* weights=weightsValue.getArray();if(!weights||weights->size()!=b.edgeCount+1)return {};for(int k=0;k<=b.edgeCount;++k)if(!array(weights->getReference(k),b.weights[k]))return {};
    }
    if(schema=="skell.native-vocal-style.v2"||schema=="skell.native-vocal-style.v3"){
        const auto f=r.getProperty("finish",{});if(!f.isObject())return {};auto& fs=s.finish;fs.enabled=true;
        if(!array(f.getProperty("crossover",{}),fs.crossover)||!array(f.getProperty("mid_db",{}),fs.midDb)||!array(f.getProperty("side_db",{}),fs.sideDb)||!array(f.getProperty("slope",{}),fs.slope)||!array(f.getProperty("threshold",{}),fs.threshold)||!field(f,"attack_ms",fs.attackMs)||!field(f,"release_ms",fs.releaseMs))return {};
        if(r.hasProperty("echo_transfer")){
            const auto e=r.getProperty("echo_transfer",{});auto& es=s.sparseEcho;double rate=0;
            if(!e.isObject()||!field(e,"sample_rate",rate)||rate!=std::floor(rate)||rate<32000||rate>192000)return {};
            es.rate=int(rate);const auto lagsValue=e.getProperty("lags",{}),matrixValue=e.getProperty("matrix",{});const auto* lags=lagsValue.getArray();const auto* matrix=matrixValue.getArray();
            if(!lags||lags->size()<1||lags->size()>6||!matrix||matrix->size()!=4*lags->size())return {};
            es.count=std::size_t(lags->size());
            for(std::size_t k=0;k<es.count;++k){double lag=0;if(!number(lags->getReference(int(k)),lag)||lag!=std::floor(lag)||lag<0||lag>2.2*rate)return {};es.lags[k]=int(lag);}
            for(std::size_t k=0;k<4*es.count;++k)if(!array(matrix->getReference(int(k)),es.matrix[k]))return {};
        }
    }else if(r.hasProperty("finish")||r.hasProperty("echo_transfer"))return {};
    if(schema=="skell.native-vocal-style.v3"){
        const auto a=r.getProperty("adaptive",{});auto& as=s.adaptive;as.enabled=true;
        if(!a.isObject()||!array(a.getProperty("crossover",{}),as.crossover)||!field(a,"strength",as.strength)||!field(a,"limit_db",as.limitDb)||!field(a,"smooth_ms",as.smoothMs))return {};
        const auto value=a.getProperty("weights",{});const auto* rows=value.getArray();if(!rows||rows->size()!=8)return {};
        for(int k=0;k<8;++k)if(!array(rows->getReference(k),as.weights[k]))return {};
    }else if(r.hasProperty("adaptive"))return {};
    std::string error;if(!validate(state,error))return {};return state;
}
}
