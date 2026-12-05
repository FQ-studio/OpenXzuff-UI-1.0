#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
struct Sample{double x,y;};
static const std::array<std::array<Sample,3>,4> shards{{
 {{{1,2},{2,4},{3,6}}},{{{4,8},{5,10},{6,12}}},
 {{{7,14},{8,16},{9,18}}},{{{10,20},{11,22},{12,24}}}
}};
static uint64_t hash64(const std::string&s){uint64_t h=14695981039346656037ull;for(unsigned char c:s){h^=c;h*=1099511628211ull;}return h;}
static int worker(int id,const std::string&out){
 if(id<0||id>3)throw std::runtime_error("worker id out of range");
 double gw=0,gb=0;for(const auto&s:shards.at((size_t)id)){double e=-s.y;gw+=2*e*s.x;gb+=2*e;}
 gw/=3;gb/=3;std::ofstream f(out);if(!f)throw std::runtime_error("gradient write failed");
 f<<id<<" 3 "<<std::setprecision(17)<<gw<<" "<<gb<<"\n";
 std::cout<<"worker "<<id<<" completed its 3-sample shard\n";return 0;
}
static int reduce(const std::string&dir,const std::string&out){
 double sw=0,sb=0;int total=0;
 for(int id=0;id<4;++id){std::ifstream f(std::filesystem::path(dir)/("worker-"+std::to_string(id)+".txt"));int got=-1,n=0;double gw=0,gb=0;
  if(!(f>>got>>n>>gw>>gb)||got!=id||n!=3)throw std::runtime_error("missing/invalid worker packet "+std::to_string(id));
  sw+=gw*n;sb+=gb*n;total+=n;
 }
 double w=-0.01*sw/total,b=-0.01*sb/total;
 std::string body="GAC\nformat_version=1\nengine=GravityNativeGDTE\nmodel_kind=linear_protocol_smoke_test\nstep=1\nweight="+std::to_string(w)+"\nbias="+std::to_string(b)+"\n";
 std::ofstream f(out,std::ios::binary);if(!f)throw std::runtime_error("GAC write failed");
 f<<body<<"checksum_fnv1a64="<<std::hex<<hash64(body)<<"\n";
 std::cout<<"aggregated 4 workers / "<<total<<" samples; wrote "<<out<<"\n";return 0;
}
int main(int argc,char**argv){try{
 if(argc==4&&std::string(argv[1])=="worker")return worker(std::stoi(argv[2]),argv[3]);
 if(argc==4&&std::string(argv[1])=="reduce")return reduce(argv[2],argv[3]);
 std::cerr<<"usage: gdte_smoke worker <id> <out> | reduce <dir> <checkpoint.gac>\n";return 2;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}}