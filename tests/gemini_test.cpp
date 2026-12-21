#include "gemini.h"
#include "voice_turn.h"
#include "cJSON.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>

using namespace kt::gemini;

static void testVoiceTurns() {
    using kt::assistant::VoiceTurn;
    auto feed=[](VoiceTurn &turn,int amplitude,int frames) {
        int16_t block[VoiceTurn::Frame];
        for(int i=0;i<VoiceTurn::Frame;++i)block[i]=500+(i%2?amplitude:-amplitude);
        for(int i=0;i<frames;++i)if(turn.finished(block))return i+1;
        return 0;
    };
    VoiceTurn idle(false);
    assert(!feed(idle,100,100));
    assert(!feed(idle,5000,2)); // button click
    assert(feed(idle,100,400)==398&&!idle.speaking);
    VoiceTurn followUp(true);
    assert(feed(followUp,0,301)==300&&!followUp.speaking);
    VoiceTurn question(true);
    assert(!feed(question,20,280));
    assert(!feed(question,400,30)&&question.speaking);
    assert(question.first<280&&question.first>250);
    assert(!feed(question,20,60)); // thinking mid-sentence
    assert(!feed(question,300,20));
    assert(feed(question,20,90)==80);
    VoiceTurn longTurn(false);
    assert(!feed(longTurn,10,20));
    assert(feed(longTurn,800,1200)==1180);
}

int main() {
    testVoiceTurns();
    char message[MessageBytes];
    assert(setup(message,sizeof(message),"\"vlinder\""));
    auto *root=cJSON_Parse(message);
    auto *config=cJSON_GetObjectItem(root,"setup");
    auto *vad=cJSON_GetObjectItem(cJSON_GetObjectItem(config,"realtimeInputConfig"),"automaticActivityDetection");
    assert(cJSON_IsTrue(cJSON_GetObjectItem(vad,"disabled")));
    assert(strstr(message,"Huidig oefenwoord: \\\"vlinder\\\""));
    cJSON_Delete(root);
    assert(setup(message,sizeof(message),nullptr));
    assert(!strstr(message,"Huidig oefenwoord:"));
    uint8_t input[AudioBytes]{0,1,2,3};
    assert(audio(message,sizeof(message),input,sizeof(input)));
    root=cJSON_Parse(message);
    auto *blob=cJSON_GetObjectItem(cJSON_GetObjectItem(root,"realtimeInput"),"audio");
    assert(!strncmp(cJSON_GetStringValue(cJSON_GetObjectItem(blob,"data")),"AAECAw",6));
    cJSON_Delete(root);
    assert(!audio(message,sizeof(message),input,3));
    assert(!audio(message,32,input,4));

    std::vector<char> frame(FrameBytes+1);
    std::vector<uint8_t> pcm(ReplyBytes);
    Reply reply{frame.data(),pcm.data()};
    auto receive=[&](const char *json) {
        const auto n=strlen(json);
        for(size_t i=0;i<n;++i)reply.receive(json+i,1,i==n-1);
    };
    receive(R"({"setupComplete":{}})");
    assert(reply.ready&&!reply.error);
    const char *turn=R"({"serverContent":{"modelTurn":{"parts":[{"text":"ignore"},{"inlineData":{"mimeType":"audio/pcm;rate=24000","data":"AAE="}},{"inlineData":{"mimeType":"audio/pcm;rate=24000","data":"AgM="}}]},"turnComplete":true,"interactionStatus":"IN_PROGRESS"}})";
    receive(turn);
    assert(reply.bytes==4&&!memcmp(pcm.data(),input,4)&&!reply.complete);
    receive(R"({"serverContent":{"turnComplete":true,"interactionStatus":"IDLE"}})");
    assert(reply.complete&&!reply.error);
    reply.bytes=ReplyBytes-2;
    receive(turn);
    assert(reply.error&&reply.bytes==ReplyBytes);
    Reply overflow{frame.data(),pcm.data()};
    overflow.receive("x",1,false);
    overflow.receive("x",FrameBytes,true);
    assert(overflow.error);
    Reply bad{frame.data(),pcm.data()};
    bad.receive("{",1,true);
    assert(bad.error&&!bad.ready);
    puts("PASS: Gemini setup, PCM framing, fragmented replies, async turns and bounds");
}
