#include "gemini.h"
#include "system_prompt.h"
#include "cJSON.h"
#include "mbedtls/base64.h"
#include <cstdio>
#include <cstring>

namespace kt::gemini {
bool setup(char *out,size_t capacity,const char *word) {
    // Reuse the message buffer until cJSON has quoted the prompt.
    const bool hasWord=word&&*word;
    const int n=snprintf(out,capacity,"%s%s%s",SystemPrompt,
        hasWord?"\nHuidig oefenwoord: ":"",hasWord?word:"");
    if(n<0||size_t(n)>=capacity)return false;
    auto *text=cJSON_CreateStringReference(out);
    char *quoted=cJSON_PrintUnformatted(text);
    cJSON_Delete(text);
    if(!quoted)return false;
    const int len=snprintf(out,capacity,
        R"({"setup":{"model":"models/gemini-live-1","generationConfig":{"responseModalities":["AUDIO"]},)"
        R"("realtimeInputConfig":{"automaticActivityDetection":{"disabled":true}},)"
        R"("systemInstruction":{"parts":[{"text":%s}]}}})",quoted);
    cJSON_free(quoted);
    return len>0&&size_t(len)<capacity;
}

bool audio(char *out,size_t capacity,const uint8_t *pcm,size_t bytes) {
    constexpr char prefix[]=R"({"realtimeInput":{"audio":{"mimeType":"audio/pcm;rate=16000","data":")";
    constexpr char suffix[]=R"("}}})";
    constexpr size_t offset=sizeof(prefix)-1;
    if(!bytes||bytes%2||bytes>AudioBytes||capacity<=offset+sizeof(suffix))return false;
    memcpy(out,prefix,offset);
    size_t len=0;
    if(mbedtls_base64_encode(reinterpret_cast<uint8_t *>(out+offset),
          capacity-offset-sizeof(suffix)+1,&len,pcm,bytes)!=0)return false;
    memcpy(out+offset+len,suffix,sizeof(suffix));
    return true;
}

void Reply::fail(const char *reason) {
    const char *empty=nullptr;
    error.compare_exchange_strong(empty,reason);
}

static cJSON *field(const cJSON *obj,const char *name) {
    return cJSON_GetObjectItemCaseSensitive(obj,name);
}
void Reply::receive(const char *data,size_t length,bool final) {
    if(error.load())return;
    if(length>FrameBytes-used) { fail("BERICHT TE GROOT");return; }
    if(length)memcpy(frame+used,data,length);
    used+=length;
    if(!final)return;
    frame[used]=0;
    auto *root=cJSON_ParseWithLengthOpts(frame,used+1,nullptr,true);
    used=0;
    if(!root) { fail("ONGELDIG BERICHT");return; }
    if(auto *problem=field(root,"error")) {
        const auto code=cJSON_GetNumberValue(field(problem,"code"));
        fail(code==429?"LIMIET BEREIKT":code==403||code==401?"CONTROLEER API KEY":"GEMINI FOUT");
    }
    if(field(root,"setupComplete"))ready=true;
    if(auto *content=field(root,"serverContent")) {
        cJSON *part;
        cJSON_ArrayForEach(part,field(field(content,"modelTurn"),"parts")) {
            auto *blob=field(part,"inlineData");
            if(!blob||cJSON_IsTrue(field(part,"thought")))continue;
            const char *mime=cJSON_GetStringValue(field(blob,"mimeType"));
            const char *encoded=cJSON_GetStringValue(field(blob,"data"));
            if(!mime||strcmp(mime,"audio/pcm;rate=24000")||!encoded) {
                fail("AUDIOFORMAAT");break;
            }
            const size_t at=bytes.load();
            size_t count=0;
            const int rc=mbedtls_base64_decode(pcm+at,ReplyBytes-at,&count,
                reinterpret_cast<const uint8_t *>(encoded),strlen(encoded));
            if(rc||count%2) {
                fail(rc==MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL?"ANTWOORD TE LANG":"AUDIOFOUT");
                break;
            }
            bytes=at+count;
        }
        const char *status=cJSON_GetStringValue(field(content,"interactionStatus"));
        if(cJSON_IsTrue(field(content,"turnComplete"))&&(!status||strcmp(status,"IN_PROGRESS")))
            complete=true;
        if(cJSON_IsTrue(field(content,"interrupted")))fail("ONDERBROKEN");
    }
    cJSON_Delete(root);
}
}
