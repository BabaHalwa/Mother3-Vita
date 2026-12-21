// SPDX-License-Identifier: GPL-2.0-only
#pragma once
namespace front {
// Persistent shader identities: do not renumber retained entries.
inline constexpr unsigned shader_count=5;
inline constexpr const char* shader_names[]{"Off","LCD3x","zFast LCD","Sharp Bilinear","Scale2x"};
inline constexpr int recommended_gpu(unsigned shader) { return shader==1?166:shader==4?222:0; }
inline constexpr unsigned cycle_shader(unsigned shader,int direction=1) {
    return (shader+shader_count+direction)%shader_count;
}
// Getter/setter injection keeps power ownership tests independent of VitaSDK.
class GpuBoost {
public:
    using Read=int(*)(); using Write=int(*)(int);
    using Log=void(*)(const char*,int,int,int,int);
    GpuBoost(Read read,Write write,Log log):read_(read),write_(write),log_(log){}
    void configure(unsigned shader,unsigned policy) {
        if(suspended_ || (configured_&&shader_==shader&&policy_==policy)) return;
        restore(); pending_=false; blocked_=false;
        configured_=true; shader_=shader; policy_=policy;
        recommendation_=recommended_gpu(shader); sample();
        if(policy==2 || !recommendation_ || actual_<=0 || actual_>=recommendation_) return;
        if(policy==0) pending_=true;
        else boost();
    }
    void answer(bool accepted) { if(!pending_||suspended_)return;pending_=false;if(accepted)boost(); }
    void sample() {
        actual_=read_();
        if(owned_ && actual_!=applied_) {
            owned_=false;blocked_=true;
            emit(actual_>0?"external-change":"read-failed",applied_,actual_,actual_>0?0:actual_);
        } else if(actual_<=0)emit("read-failed",requested_,actual_,actual_);
    }
    void suspend() {
        if(suspended_)return;
        restore();pending_=false;suspended_=true;
    }
    void resume() {
        if(!suspended_)return;
        suspended_=false;
        // A plugin's override survives resume until an explicit setting change.
        if(!blocked_)configured_=false;
    }
    void shutdown() { pending_=false;restore(); }
    bool pending()const{return pending_;}
    bool owned()const{return owned_;}
    int actual()const{return actual_;}
    int requested()const{return requested_;}
    int recommendation()const{return recommendation_;}
    int result()const{return result_;}
private:
    void emit(const char* event,int target,int actual,int result) {
        if(log_)log_(event,target,actual,result,owned_?1:0);
    }
    void boost() {
        sample();
        if(blocked_ || actual_<=0 || actual_>=recommendation_)return;
        const int before=actual_;
        requested_=recommendation_;result_=write_(requested_);actual_=read_();
        owned_=result_>=0 && actual_==requested_;
        if(owned_){previous_=before;applied_=actual_;}
        emit(owned_?"boost":"boost-failed",requested_,actual_,result_);
    }
    void restore() {
        if(!owned_)return;
        sample();
        if(!owned_)return;
        requested_=previous_;result_=write_(requested_);actual_=read_();
        owned_=false;
        emit(result_>=0&&actual_==requested_?"restore":"restore-failed",requested_,actual_,result_);
    }
    Read read_;Write write_;Log log_;
    unsigned shader_=0,policy_=0;
    int actual_=0,previous_=0,applied_=0,requested_=0,recommendation_=0,result_=0;
    bool configured_=false,owned_=false,pending_=false,suspended_=false,blocked_=false;
};
} // namespace front
