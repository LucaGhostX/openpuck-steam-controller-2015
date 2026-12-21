#pragma once
#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using Bytes=std::vector<uint8_t>;
struct File {
 Bytes *data=nullptr; size_t pos=0;
 explicit operator bool() const{return data!=nullptr;}
 size_t size()const{return data?data->size():0;}
 bool seek(size_t p){if(!data||p>size())return false;pos=p;return true;}
 size_t read(uint8_t*p,size_t n){if(!data)return 0;n=std::min(n,size()-pos);if(n)std::memcpy(p,data->data()+pos,n);pos+=n;return n;}
 size_t write(const uint8_t*p,size_t n){if(!data)return 0;data->resize(std::max(size(),pos+n));if(n)std::memcpy(data->data()+pos,p,n);pos+=n;return n;}
 void close(){data=nullptr;}
};
struct LittleFSConfig { void setAutoFormat(bool){} };
struct FSInfo { uint64_t totalBytes=65536, usedBytes=0; size_t blockSize=4096; };
struct MockFS {
 FSInfo stats{}; bool infoOK=true;
 bool info(FSInfo &out){out=stats;return infoOK;}
 std::map<std::string,Bytes> files;
 bool mountOK=true, renameOK=true;
 bool begin(){return mountOK;}
 void setConfig(const LittleFSConfig&){}
 bool format(){return false;}
 bool exists(const char*p){return files.count(p);}
 File open(const char*p,const char*mode){if(*mode=='w'){files[p].clear();return {&files[p]};}return exists(p)?File{&files[p]}:File{};}
 bool remove(const char*p){return files.erase(p)>0;}
 bool rename(const char*a,const char*b){if(!renameOK||!exists(a))return false;files[b]=std::move(files[a]);files.erase(a);return true;}
};
extern MockFS LittleFS;
