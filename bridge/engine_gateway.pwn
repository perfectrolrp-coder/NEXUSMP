#include <gateway_config>
#if !defined BRIDGE_TEST_HOST
    #include <legacy_host>
    #include <float>
#endif
#pragma dynamic 16384
#define SLOTS (1000)
#define HTTP_POST (2)
new boot, generation[SLOTS], sequence[SLOTS], shownSeq[SLOTS], timer, scan;
#if BRIDGE_UI
#define DIALOG_MIN (30000)
#define DIALOG_MAX (32767)
new uiEpoch[SLOTS],lastUISeq[SLOTS],bridgeDialogId[SLOTS],bridgeDialogSerial[SLOTS],bridgeDialogStyle[SLOTS],nextDialogId[SLOTS],lastGameText[SLOTS],pendingDialogSeq[SLOTS],pendingDialogTime[SLOTS];
#endif
new const hexDigits[]="0123456789abcdef";
stock EncodeHex(const input[],out[],cap)
{
    new n=strlen(input);
    if (n*2+1>cap) return 0;
    for(new i;i<n;i++)
    {
        if(input[i]<32||input[i]==127||input[i]>255) return 0;
        out[i*2]=hexDigits[(input[i]>>4)&15];
        out[i*2+1]=hexDigits[input[i]&15];
    }
    out[n*2]=0;return 1;
}
stock HexValue(c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    return -1;
}
stock DecodeHex(const input[],out[],cap,bool:multiline=false)
{
    new n=strlen(input),a,b,j;
    if(n%2||n/2>=cap)return 0;
    for(new i=0;i<n;i+=2)
    {
        a=HexValue(input[i]);b=HexValue(input[i+1]);
        if(a<0||b<0)return 0;
        new ch=(a<<4)|b;
        if((ch<32&&!(multiline&&(ch==9||ch==10||ch==13)))||ch==127)return 0;
        out[j++]=ch;
    }
    out[j]=0;return 1;
}
stock NextWord(const input[],&pos,out[],size)
{
    new i;
    while(input[pos]==' ')pos++;
    while(input[pos]&&input[pos]!=' ')
    {
        if(i>=size-1)return 0;
        out[i++]=input[pos++];
    }
    out[i]=0;return i>0;
}
stock PostEvent(id,const op[],const text[]="")
{
    if(id<0||id>=SLOTS||generation[id]<=0)return 0;
    new body[768];
    if(sequence[id]>=2147483647)return 0;
    sequence[id]++;
    if(!strcmp(op,"sync"))
    {
        new name[25],encoded[49],Float:x,Float:y,Float:z;
        if(!GetPlayerName(id,name,sizeof name)||!EncodeHex(name,encoded,sizeof encoded)||!GetPlayerPos(id,x,y,z))return 0;
        format(body,sizeof body,"key=%s&boot=%d&slot=%d&gen=%d&seq=%d&op=sync&after=%d&name=%s&x=%.4f&y=%.4f&z=%.4f&ui=%d",BRIDGE_KEY,boot,id,generation[id],sequence[id],shownSeq[id],encoded,x,y,z,BRIDGE_UI);
    }
    else if(!strcmp(op,"leave"))
        format(body,sizeof body,"key=%s&boot=%d&slot=%d&gen=%d&seq=%d&op=leave",BRIDGE_KEY,boot,id,generation[id],sequence[id]);
    else
    {
        new encoded[241];
        if(!EncodeHex(text,encoded,sizeof encoded))return 0;
        format(body,sizeof body,"key=%s&boot=%d&slot=%d&gen=%d&seq=%d&op=%s&text=%s",BRIDGE_KEY,boot,id,generation[id],sequence[id],op,encoded);
    }
    return HTTP(id,HTTP_POST,BRIDGE_URL,body,"OnEngineBridgeHTTP");
}
stock ReadNumber(const input[],&pos,&value)
{
    new word[11],n;
    if(!NextWord(input,pos,word,sizeof word))return 0;
    for(new i;i<strlen(word);i++)
    {
        new digit=word[i]-'0';
        if(digit<0||digit>9||n>(2147483647-digit)/10)return 0;
        n=n*10+digit;
    }
    value=n;return 1;
}
stock ReadColor(const input[],&pos,&color)
{
    new word[9],result;
    if(!NextWord(input,pos,word,sizeof word)||strlen(word)!=8)return 0;
    for(new i;i<8;i++)
    {
        new digit=HexValue(word[i]);if(digit<0)return 0;
        result=(result<<4)|digit;
    }
    color=result;return 1;
}
stock DecodeField(const input[],out[],cap,bool:multiline=false)
{
    if(!strcmp(input,"-")){out[0]=0;return 1;}
    return DecodeHex(input,out,cap,multiline);
}
#if BRIDGE_UI
stock CloseBridgeDialog(id)
{
    if(bridgeDialogId[id])ShowPlayerDialog(id,-1,0,"","","","");
    bridgeDialogId[id]=0;bridgeDialogSerial[id]=0;bridgeDialogStyle[id]=0;
}
stock ResetBridgeUI(id)
{
    uiEpoch[id]=0;lastUISeq[id]=0;bridgeDialogId[id]=0;bridgeDialogSerial[id]=0;bridgeDialogStyle[id]=0;
    lastGameText[id]=0;pendingDialogSeq[id]=0;pendingDialogTime[id]=0;
}
stock HandleUI(index,const data[],pos,seq)
{
    if(seq<=lastUISeq[index]||pendingDialogSeq[index])return 0;
    new epoch,msgseq,color,ds,did,style,gs,remaining,gstyle;
    new word[2049],msg[201],title[65],b1[33],b2[33],body[1025],gtext[145];
    // Parse and validate the complete response before altering the host.
    if(!ReadNumber(data,pos,epoch)||!epoch||epoch<uiEpoch[index]||!ReadNumber(data,pos,msgseq))return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,msg,sizeof msg)||!ReadColor(data,pos,color))return 0;
    if(!ReadNumber(data,pos,ds)||!ReadNumber(data,pos,did)||did>32767||!ReadNumber(data,pos,style)||style>5||style==3)return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,title,sizeof title))return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,b1,sizeof b1))return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,b2,sizeof b2))return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,body,sizeof body,true))return 0;
    if(!ReadNumber(data,pos,gs)||!ReadNumber(data,pos,remaining)||remaining>60000||!ReadNumber(data,pos,gstyle)||gstyle>6)return 0;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeField(word,gtext,sizeof gtext))return 0;
    while(data[pos]==' ')pos++;
    if(data[pos])return 0;
    if(gs&&(!remaining||!strlen(gtext)))return 0;
    if(msgseq&&!strlen(msg))return 0;
    lastUISeq[index]=seq;
    if(epoch!=uiEpoch[index])
    {
        CloseBridgeDialog(index);lastGameText[index]=0;
        uiEpoch[index]=epoch;
    }
    if(msgseq>shownSeq[index]&&SendClientMessage(index,color,msg))shownSeq[index]=msgseq;
    if(!ds)CloseBridgeDialog(index);
    else if(ds!=bridgeDialogSerial[index])
    {
        CloseBridgeDialog(index);
        if(!nextDialogId[index])nextDialogId[index]=DIALOG_MIN;
        // Never recycle dialog IDs within this filterscript instance/player slot.
        if(nextDialogId[index]<=DIALOG_MAX)
        {
            new hostid=nextDialogId[index]++;
            if(ShowPlayerDialog(index,hostid,style,title,body,b1,b2))
            {
                bridgeDialogId[index]=hostid;bridgeDialogSerial[index]=ds;bridgeDialogStyle[index]=style;
            }
        }
    }
    if(gs>lastGameText[index]&&GameTextForPlayer(index,gtext,remaining,gstyle))lastGameText[index]=gs;
    return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[])
{
    // Other host dialogs are never forwarded or consumed.
    if(dialogid<DIALOG_MIN||dialogid>DIALOG_MAX)return 0;
    if(playerid<0||playerid>=SLOTS||dialogid!=bridgeDialogId[playerid]||!bridgeDialogSerial[playerid]||!uiEpoch[playerid])return 1;
    new serial=bridgeDialogSerial[playerid],style=bridgeDialogStyle[playerid],encoded[241],body[768];
    bridgeDialogId[playerid]=0;bridgeDialogSerial[playerid]=0;bridgeDialogStyle[playerid]=0;
    if(response!=0&&response!=1)return 1;
    if(!response||(style!=2&&style!=4&&style!=5))listitem=-1;
    if(listitem< -1||listitem>4096||!EncodeHex(inputtext,encoded,sizeof encoded)||sequence[playerid]>=2147483647)return 1;
    // Empty response is a single sentinel, preserving all supplied bytes.
    if(!strlen(encoded)){encoded[0]='-';encoded[1]=0;}
    sequence[playerid]++;
    format(body,sizeof body,"key=%s&boot=%d&slot=%d&gen=%d&seq=%d&op=dialog&epoch=%d&serial=%d&accepted=%d&listitem=%d&text=%s",BRIDGE_KEY,boot,playerid,generation[playerid],sequence[playerid],uiEpoch[playerid],serial,response,listitem,encoded);
    lastUISeq[playerid]=sequence[playerid];
    pendingDialogSeq[playerid]=sequence[playerid];pendingDialogTime[playerid]=GetTickCount();
    if(!HTTP(playerid,HTTP_POST,BRIDGE_URL,body,"OnEngineBridgeHTTP"))pendingDialogSeq[playerid]=0;
    return 1;
}
#endif
forward OnEngineBridgeHTTP(index,response_code,const data[]);
public OnEngineBridgeHTTP(index,response_code,const data[])
{
    if(index<0||index>=SLOTS||!IsPlayerConnected(index)||response_code!=200)return 1;
    new pos,word[401],gen,seq,msgseq,text[201],bool:ui;
    if(!NextWord(data,pos,word,sizeof word))return 1;
    if(!strcmp(word,"OKUI"))ui=true;
    else if(strcmp(word,"OK"))return 1;
    if(!ReadNumber(data,pos,gen)||gen!=generation[index])return 1;
    if(!ReadNumber(data,pos,seq)||!seq||seq>sequence[index])return 1;
    if(!NextWord(data,pos,word,sizeof word))return 1; // engine player id
    #if BRIDGE_UI
    if(ui){HandleUI(index,data,pos,seq);return 1;}
    if(pendingDialogSeq[index]==seq)pendingDialogSeq[index]=0;
    #else
    if(ui)return 1;
    #endif
    if(!ReadNumber(data,pos,msgseq)||msgseq<=shownSeq[index])return 1;
    if(!NextWord(data,pos,word,sizeof word)||!DecodeHex(word,text,sizeof text))return 1;
    new color=-1;
    if(data[pos]&&!ReadColor(data,pos,color))return 1;
    if(SendClientMessage(index,color,text))shownSeq[index]=msgseq;
    return 1;
}
forward EngineBridgeTick();
public EngineBridgeTick()
{
    // At most one sync per 100ms; round robin over active host clients.
    for(new i=0;i<SLOTS;i++)
    {
        new id=scan;scan=(scan+1)%SLOTS;
        if(IsPlayerConnected(id)&&!IsPlayerNPC(id)&&generation[id]>0)
        {
            #if BRIDGE_UI
            if(pendingDialogSeq[id])
            {
                if(GetTickCount()-pendingDialogTime[id]<3000)continue;
                pendingDialogSeq[id]=0;
            }
            #endif
            PostEvent(id,"sync");return 1;
        }
    }
    return 1;
}
public OnFilterScriptInit()
{
    boot=random(2147483000)+1;
    for(new i=0;i<SLOTS;i++)if(IsPlayerConnected(i)&&!IsPlayerNPC(i))generation[i]=1;
    timer=SetTimer("EngineBridgeTick",100,true);
    return 1;
}
public OnFilterScriptExit()
{
    KillTimer(timer);
    for(new i=0;i<SLOTS;i++)if(IsPlayerConnected(i)&&generation[i]>0)
    {
        #if BRIDGE_UI
        CloseBridgeDialog(i);
        #endif
        PostEvent(i,"leave");
    }
    return 1;
}
public OnPlayerConnect(playerid)
{
    if(playerid>=0&&playerid<SLOTS&&!IsPlayerNPC(playerid))
    {
        if(generation[playerid]>=2147483647)return 1;
        generation[playerid]++;sequence[playerid]=0;shownSeq[playerid]=0;
        #if BRIDGE_UI
        ResetBridgeUI(playerid);
        #endif
    }
    return 1;
}
public OnPlayerDisconnect(playerid,reason)
{
    if(playerid>=0&&playerid<SLOTS&&generation[playerid]>0)PostEvent(playerid,"leave");
    return 1;
}
public OnPlayerText(playerid,const text[])
{
    #if BRIDGE_UI
    if(playerid>=0&&playerid<SLOTS&&pendingDialogSeq[playerid])return 1;
    #endif
    PostEvent(playerid,"chat",text);return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    #if BRIDGE_UI
    if(playerid>=0&&playerid<SLOTS&&pendingDialogSeq[playerid])return 0;
    #endif
    PostEvent(playerid,"command",cmdtext);return 0;
}
