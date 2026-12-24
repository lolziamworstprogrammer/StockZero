#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unordered_map>
#include <cstring>
#include <limits>
#include <map>
#include <cstdint>
#include <zlib.h>
#ifdef ZERO_USE_ONNX
#include <onnxruntime_cxx_api.h>
#endif
namespace z {

struct M{int f=-1,t=-1,p=0;bool ep=false,cs=false;};
std::string mt(M m){std::string s; s+=char('a'+m.f%8);s+=char('1'+m.f/8);s+=char('a'+m.t%8);s+=char('1'+m.t/8);if(m.p)s+=char(std::tolower(" pnbrqk"[m.p]));return s;}
struct B{
 std::array<int,64>a{};int side=0,cr=15,ep=-1,half=0,full=1,k[2]={4,60};
 bool atk(int s,int c)const{int f=s%8,r=s/8,dr=c==0?1:-1;for(int df:{-1,1}){int x=f+df,y=r-dr;if(x>=0&&x<8&&y>=0&&y<8&&a[y*8+x]==(c==0?1:-1))return true;}
 int kf[]={1,2,2,1,-1,-2,-2,-1},kr[]={2,1,-1,-2,-2,-1,1,2};for(int i=0;i<8;i++){int x=f+kf[i],y=r+kr[i];if(x>=0&&x<8&&y>=0&&y<8&&a[y*8+x]==(c==0?2:-2))return true;}
 for(int df=-1;df<=1;df++)for(int dy=-1;dy<=1;dy++)if(df||dy){int x=f+df,y=r+dy;if(x>=0&&x<8&&y>=0&&y<8&&a[y*8+x]==(c==0?6:-6))return true;}
 int d[8][2]={{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};for(int i=0;i<8;i++){int x=f+d[i][0],y=r+d[i][1],n=1;while(x>=0&&x<8&&y>=0&&y<8){int p=a[y*8+x];if(p){if((p>0?0:1)==c){int q=std::abs(p);if(q==5||(q==6&&n==1)||(i<4&&q==4)||(i>=4&&q==3))return true;}break;}x+=d[i][0];y+=d[i][1];n++;}}return false;}
 bool check(int c)const{return atk(k[c],1-c);}
 void play(M m){int p=a[m.f],cap=m.ep?a[m.t+(side==0?-8:8)]:a[m.t];a[m.f]=0;if(m.ep)a[m.t+(side==0?-8:8)]=0;a[m.t]=m.p?(side==0?m.p:-m.p):p;if(std::abs(p)==6)k[side]=m.t;
 if(m.cs){if(m.t==6){a[5]=a[7];a[7]=0;}if(m.t==2){a[3]=a[0];a[0]=0;}if(m.t==62){a[61]=a[63];a[63]=0;}if(m.t==58){a[59]=a[56];a[56]=0;}}
 if(p==6)cr&=~3;if(p==-6)cr&=~12;if(m.f==0||m.t==0)cr&=~2;if(m.f==7||m.t==7)cr&=~1;if(m.f==56||m.t==56)cr&=~8;if(m.f==63||m.t==63)cr&=~4;
 ep=std::abs(p)==1&&std::abs(m.t-m.f)==16?(m.t+m.f)/2:-1;half=(std::abs(p)==1||cap)?0:half+1;if(side)full++;side=1-side;}
 std::vector<M> legal()const{std::vector<M>v;auto add=[&](int f,int t,int p=0,bool e=false,bool c=false){v.push_back({f,t,p,e,c});};
 for(int s=0;s<64;s++){int p=a[s];if(!p||(p>0?0:1)!=side)continue;int f=s%8,r=s/8,q=std::abs(p),d=side==0?1:-1;
 if(q==1){int y=r+d;if(y>=0&&y<8&&!a[y*8+f]){if(y==0||y==7)for(int x=2;x<=5;x++)add(s,y*8+f,x);else add(s,y*8+f);if((side==0?r==1:r==6)&&!a[(r+2*d)*8+f])add(s,(r+2*d)*8+f);}
 for(int df:{-1,1}){int x=f+df;if(x<0||x>7||y<0||y>7)continue;int t=y*8+x;if(a[t]&&(a[t]>0?0:1)!=side){if(y==0||y==7)for(int z=2;z<=5;z++)add(s,t,z);else add(s,t);}else if(t==ep)add(s,t,0,true);}}
 else if(q==2){int ds[]={17,15,10,6,-6,-10,-15,-17};for(int x:ds){int t=s+x;if(t>=0&&t<64&&std::abs(t%8-f)<=2&&(!a[t]||(a[t]>0?0:1)!=side))add(s,t);}}
 else{int ds[8][2]={{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};int lo=q==3?4:0,hi=q==4?4:8;for(int i=lo;i<hi;i++){int x=f+ds[i][0],y=r+ds[i][1];while(x>=0&&x<8&&y>=0&&y<8){int t=y*8+x;if(!a[t])add(s,t);else{if((a[t]>0?0:1)!=side)add(s,t);break;}if(q==6)break;x+=ds[i][0];y+=ds[i][1];}}
 if(q==6&&!check(side)){if(side==0&&s==4){if((cr&1)&&!a[5]&&!a[6]&&!atk(5,1)&&!atk(6,1))add(s,6,0,false,true);if((cr&2)&&!a[1]&&!a[2]&&!a[3]&&!atk(3,1)&&!atk(2,1))add(s,2,0,false,true);}if(side==1&&s==60){if((cr&4)&&!a[61]&&!a[62]&&!atk(61,0)&&!atk(62,0))add(s,62,0,false,true);if((cr&8)&&!a[57]&&!a[58]&&!a[59]&&!atk(59,0)&&!atk(58,0))add(s,58,0,false,true);}}}}
 std::vector<M>out;for(M m:v){B n=*this;n.play(m);if(!n.check(side))out.push_back(m);}return out;}
 bool fen(std::string s){std::istringstream in(s);std::string pl,t,c,e;if(!(in>>pl>>t>>c>>e>>half>>full))return false;a.fill(0);int r=7,f=0;for(char x:pl){if(x=='/'){r--;f=0;}else if(std::isdigit(x))f+=x-'0';else{std::string pcs=" pnbrqk";int q=pcs.find(char(std::tolower(x)));if(q<1||r<0||f>7)return false;a[r*8+f]=std::isupper(x)?q:-q;if(q==6)k[std::isupper(x)?0:1]=r*8+f;f++;}}side=t=="w"?0:1;cr=(c.find('K')!=std::string::npos?1:0)|(c.find('Q')!=std::string::npos?2:0)|(c.find('k')!=std::string::npos?4:0)|(c.find('q')!=std::string::npos?8:0);ep=e=="-"?-1:(e[1]-'1')*8+e[0]-'a';return true;}
 static B start(){B b;b.fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");return b;}
 std::string key()const{std::string s;s.reserve(67);for(int p:a)s.push_back(char(p+6));s.push_back(char(side));s.push_back(char(cr));s.push_back(char(ep+1));return s;}
};
std::uint64_t perft(B b,int depth){if(depth==0)return 1;std::uint64_t n=0;for(M m:b.legal()){B x=b;x.play(m);n+=perft(x,depth-1);}return n;}
void display(const B&b){for(int r=7;r>=0;r--){std::cout<<r+1<<" ";for(int f=0;f<8;f++){int p=b.a[r*8+f];char ch=p? " pnbrqk"[std::abs(p)]:'.';if(p<0)ch=char(std::toupper(ch));std::cout<<ch<<" ";}std::cout<<"\n";}std::cout<<"  a b c d e f g h\n";std::cout<<"Side: "<<(b.side?"black":"white")<<"  Castling: ";if(!b.cr)std::cout<<"-";else{if(b.cr&1)std::cout<<"K";if(b.cr&2)std::cout<<"Q";if(b.cr&4)std::cout<<"k";if(b.cr&8)std::cout<<"q";}std::cout<<"  EP: "<<(b.ep<0?"-":std::string(1,char('a'+b.ep%8))+char('1'+b.ep/8))<<"\n";}
struct PbTensor { std::vector<std::uint32_t> shape; std::vector<float> data; };
static bool pb_varint(const std::string& s,std::size_t& p,std::uint64_t& v){v=0;int shift=0;while(p<s.size()&&shift<64){unsigned char c=(unsigned char)s[p++];v|=std::uint64_t(c&127)<<shift;if(!(c&128))return true;shift+=7;}return false;}
static bool pb_bytes(const std::string& s,std::size_t& p,std::string& out){std::uint64_t n;if(!pb_varint(s,p,n)||n>s.size()-p)return false;out.assign(s.data()+p,(std::size_t)n);p+=(std::size_t)n;return true;}
static bool pb_skip(const std::string& s,std::size_t& p,int wire){std::uint64_t n;if(wire==0)return pb_varint(s,p,n);if(wire==1){if(s.size()-p<8)return false;p+=8;return true;}if(wire==2){if(!pb_varint(s,p,n)||n>s.size()-p)return false;p+=(std::size_t)n;return true;}if(wire==5){if(s.size()-p<4)return false;p+=4;return true;}return false;}
static bool parse_pb_tensor(const std::string& bytes,PbTensor& t,std::string& name,std::string& dtype){
 std::size_t p=0;std::string raw;
 while(p<bytes.size()){std::uint64_t tag;if(!pb_varint(bytes,p,tag)||!tag)return false;int field=int(tag>>3),wire=int(tag&7);
  if((field==1||field==2||field==4)&&wire==2){std::string v;if(!pb_bytes(bytes,p,v))return false;if(field==1)name=v;else if(field==2)dtype=v;else raw=std::move(v);}
  else if(field==3&&wire==2){std::string packed;if(!pb_bytes(bytes,p,packed))return false;std::size_t q=0;while(q<packed.size()){std::uint64_t v;if(!pb_varint(packed,q,v)||v>std::numeric_limits<std::uint32_t>::max())return false;t.shape.push_back((std::uint32_t)v);}}
  else if(field==3&&wire==0){std::uint64_t v;if(!pb_varint(bytes,p,v)||v>std::numeric_limits<std::uint32_t>::max())return false;t.shape.push_back((std::uint32_t)v);}
  else if(!pb_skip(bytes,p,wire))return false;
 }
 std::size_t count=1;for(auto d:t.shape){if(d&&count>std::numeric_limits<std::size_t>::max()/d)return false;count*=d;}
 if(dtype=="int64")return raw.size()==count*sizeof(std::int64_t)&&!name.empty();
 if(dtype!="float32"||raw.size()!=count*sizeof(float))return false;
 t.data.resize(count);if(count)std::memcpy(t.data.data(),raw.data(),raw.size());return !name.empty();
}
static bool inflate_gzip(const std::string& compressed,std::string& plain){
 z_stream zs{};zs.next_in=(Bytef*)compressed.data();zs.avail_in=(uInt)compressed.size();
 if(inflateInit2(&zs,16+MAX_WBITS)!=Z_OK)return false;
 char buffer[65536];int ret=Z_OK;plain.clear();
 while(ret==Z_OK){zs.next_out=(Bytef*)buffer;zs.avail_out=sizeof(buffer);ret=inflate(&zs,Z_NO_FLUSH);plain.append(buffer,sizeof(buffer)-zs.avail_out);}
 inflateEnd(&zs);return ret==Z_STREAM_END;
}
struct ZeroResNet {
 std::map<std::string,PbTensor> tensors;
 const PbTensor* get(const std::string& n)const{auto i=tensors.find(n);return i==tensors.end()?nullptr:&i->second;}
 bool tensor(const std::string& n,std::size_t count,const float*& p)const{auto*t=get(n);if(!t||t->data.size()!=count)return false;p=t->data.data();return true;}
 static bool load(const std::string& path,ZeroResNet& net,std::uint64_t& step){
  std::ifstream in(path,std::ios::binary);if(!in)return false;std::string compressed((std::istreambuf_iterator<char>(in)),{}),raw;if(compressed.empty()||!inflate_gzip(compressed,raw))return false;
  std::size_t p=0;std::uint64_t version=0,channels=0,blocks=0,planes=0;std::string arch;std::map<std::string,PbTensor> parsed;
  while(p<raw.size()){std::uint64_t tag;if(!pb_varint(raw,p,tag)||!tag)return false;int field=int(tag>>3),wire=int(tag&7);
   if((field==2||field==7)&&wire==2){std::string value;if(!pb_bytes(raw,p,value))return false;if(field==2)arch=value;else{PbTensor t;std::string name,dtype;if(!parse_pb_tensor(value,t,name,dtype)||parsed.count(name))return false;parsed.emplace(name,std::move(t));}}
   else if((field==1||field==3||field==4||field==5||field==6)&&wire==0){std::uint64_t v;if(!pb_varint(raw,p,v))return false;if(field==1)version=v;else if(field==3)channels=v;else if(field==4)blocks=v;else if(field==5)planes=v;else if(field==6)step=v;}
   else if(!pb_skip(raw,p,wire))return false;
  }
  if(version!=1||arch!="zero-resnet-v1"||channels!=64||blocks!=4||planes!=13||parsed.empty())return false;
  net.tensors=std::move(parsed);
  const float* q=nullptr;
  const std::pair<const char*,std::size_t> required[]={{"stem.0.weight",64*13*9},{"stem.1.weight",64},{"stem.1.bias",64},{"stem.1.running_mean",64},{"stem.1.running_var",64},{"policy_conv.weight",2*64},{"policy_conv.bias",2},{"policy_fc.weight",4096*128},{"policy_fc.bias",4096},{"value_conv.weight",64},{"value_conv.bias",1},{"value_fc.weight",64*64},{"value_fc.bias",64},{"value_out.weight",3*64},{"value_out.bias",3}};
  for(auto& x:required)if(!net.tensor(x.first,x.second,q))return false;
  for(int b=0;b<4;b++)for(int c=1;c<=2;c++){std::string pre="tower."+std::to_string(b)+".";std::string conv=pre+"conv"+std::to_string(c)+".weight",bn=pre+"bn"+std::to_string(c)+".";if(!net.tensor(conv,64*64*9,q))return false;for(const char* suffix:{"weight","bias","running_mean","running_var"})if(!net.tensor(bn+suffix,64,q))return false;}
  return true;
 }
 bool conv(const std::vector<float>& x,int ic,int oc,int k,const std::string& name,std::vector<float>& y)const{
  const float *w,*bias=nullptr;if(!tensor(name+".weight",(std::size_t)oc*ic*k*k,w))return false;
  auto*bt=get(name+".bias");if(bt){if(bt->data.size()!=(std::size_t)oc)return false;bias=bt->data.data();}
  y.assign((std::size_t)oc*64,0);
  for(int o=0;o<oc;o++)for(int r=0;r<8;r++)for(int c=0;c<8;c++){float sum=bias?bias[o]:0;
   for(int i=0;i<ic;i++)for(int ky=0;ky<k;ky++)for(int kx=0;kx<k;kx++){int yy=r+ky-k/2,xx=c+kx-k/2;if(yy<0||yy>=8||xx<0||xx>=8)continue;sum+=w[((o*ic+i)*k+ky)*k+kx]*x[(std::size_t)i*64+yy*8+xx];}
   y[(std::size_t)o*64+r*8+c]=sum;
  }return true;
 }
 bool bn_relu(std::vector<float>& x,const std::string& name)const{
  const float *g,*b,*m,*v;if(!tensor(name+".weight",64,g)||!tensor(name+".bias",64,b)||!tensor(name+".running_mean",64,m)||!tensor(name+".running_var",64,v))return false;
  for(int c=0;c<64;c++){float scale=g[c]/std::sqrt(v[c]+1e-5f),shift=b[c]-m[c]*scale;for(int i=0;i<64;i++){float& z=x[(std::size_t)c*64+i];z=std::max(0.0f,z*scale+shift);}}return true;
 }
 bool linear(const std::vector<float>& x,int ni,int no,const std::string& name,std::vector<float>& y)const{
  const float *w,*b;if(!tensor(name+".weight",(std::size_t)ni*no,w)||!tensor(name+".bias",no,b)||x.size()!=(std::size_t)ni)return false;
  y.resize(no);for(int o=0;o<no;o++){float s=b[o];for(int i=0;i<ni;i++)s+=w[(std::size_t)o*ni+i]*x[i];y[o]=s;}return true;
 }
 bool infer(const B& b,const std::vector<M>& moves,std::vector<double>& priors,double& value,std::vector<double>* rawPriors=nullptr)const{
  std::vector<float>x(13*64,0);for(int sq=0;sq<64;sq++)if(b.a[sq]){int plane=(b.a[sq]>0?0:6)+std::abs(b.a[sq])-1;x[(std::size_t)plane*64+sq]=1.0f;}for(int sq=0;sq<64;sq++)x[12*64+sq]=(float)b.side;
  std::vector<float> y;if(!conv(x,13,64,3,"stem.0",y)||!bn_relu(y,"stem.1"))return false;x.swap(y);
  for(int block=0;block<4;block++){std::vector<float> residual=x,a,c;std::string pre="tower."+std::to_string(block)+".";if(!conv(x,64,64,3,pre+"conv1",a)||!bn_relu(a,pre+"bn1")||!conv(a,64,64,3,pre+"conv2",c))return false;
   const float *g,*be,*mean,*var;std::string bn=pre+"bn2.";if(!tensor(bn+"weight",64,g)||!tensor(bn+"bias",64,be)||!tensor(bn+"running_mean",64,mean)||!tensor(bn+"running_var",64,var))return false;
   for(int ch=0;ch<64;ch++){float scale=g[ch]/std::sqrt(var[ch]+1e-5f),shift=be[ch]-mean[ch]*scale;for(int i=0;i<64;i++){std::size_t z=(std::size_t)ch*64+i;c[z]=std::max(0.0f,c[z]*scale+shift+residual[z]);}}x.swap(c);
  }
  if(!conv(x,64,2,1,"policy_conv",y))return false;for(float& z:y)z=std::max(0.0f,z);
  std::vector<float> policyInput=y,logits;if(!linear(policyInput,128,4096,"policy_fc",logits))return false;
  if(!conv(x,64,1,1,"value_conv",y))return false;for(float& z:y)z=std::max(0.0f,z);
  std::vector<float> valueInput=y,hidden,out;if(!linear(valueInput,64,64,"value_fc",hidden))return false;for(float& z:hidden)z=std::max(0.0f,z);if(!linear(hidden,64,3,"value_out",out))return false;
  float vmax=*std::max_element(out.begin(),out.end()),den=0;for(float& z:out){z=std::exp(z-vmax);den+=z;}if(!(den>0))return false;value=(out[2]-out[0])/den;
  double mx=-1e100;for(M m:moves)mx=std::max(mx,(double)logits[m.f*64+m.t]);priors.resize(moves.size());double total=0;for(std::size_t i=0;i<moves.size();i++){priors[i]=std::exp(((double)logits[moves[i].f*64+moves[i].t]-mx)/2.0);total+=priors[i];}if(!(total>0)||!std::isfinite(total)){double p=moves.empty()?0:1.0/moves.size();for(double& z:priors)z=p;}else for(double& z:priors)z/=total;if(rawPriors)*rawPriors=priors;for(double& z:priors)z=0.90*z+0.10/(double)moves.size();return true;
 }
};

struct Net{
 static constexpr int H=16;
 std::unique_ptr<ZeroResNet> resnet;
 bool load_pb_gz(const std::string& f){auto model=std::make_unique<ZeroResNet>();std::uint64_t step=0;if(!ZeroResNet::load(f,*model,step)){std::cerr<<"Invalid Zero ResNet protobuf checkpoint: "<<f<<std::endl;return false;}resnet=std::move(model);std::cerr<<"Zero ResNet loaded: "<<f<<" (step "<<step<<")"<<std::endl;return true;}
 using Hidden=std::array<double,H>;
 std::array<double,768*H>in{};std::array<double,4096*H>out{};std::array<double,4096>outBias{};
 std::array<double,H>hiddenBias{},valueWeight{};std::array<double,2*H>sideBias{};double valueBias=0;
 Net(){std::mt19937 r(0x5A17u);std::normal_distribution<double>d(0.0,0.025);for(double&x:in)x=d(r);for(double&x:out)x=d(r);for(double&x:valueWeight)x=d(r);}
 static int feature(int piece,int square){return ((piece>0?0:6)+std::abs(piece)-1)*64+square;}
 Hidden hidden(const B&b)const{Hidden h{};for(int j=0;j<H;j++)h[j]=hiddenBias[j]+sideBias[b.side*H+j];for(int s=0;s<64;s++)if(b.a[s]){int f=feature(b.a[s],s);for(int j=0;j<H;j++)h[j]+=in[f*H+j];}for(double&x:h)x=std::tanh(x);return h;}
 double logit(const Hidden&h,M m)const{int k=m.f*64+m.t;double x=outBias[k];for(int j=0;j<H;j++)x+=h[j]*out[k*H+j];return x;}
 double material(const B&b)const{static constexpr double piece[7]={0,1.0,3.2,3.3,5.0,9.0,0};double x=0;for(int s=0;s<64;s++)if(b.a[s])x+=(b.a[s]>0?1.0:-1.0)*piece[std::abs(b.a[s])];return (b.side?-1.0:1.0)*x/20.0;}
 double val(const B&b,const Hidden&h)const{double x=valueBias+material(b);for(int j=0;j<H;j++)x+=h[j]*valueWeight[j];return std::tanh(x);}
 double val(const B&b)const{return val(b,hidden(b));}
 bool load_onnx(const std::string& f){
  resnet.reset();
#ifdef ZERO_USE_ONNX
  try { std::ifstream file(f,std::ios::binary); if(!file){std::cerr<<"Cannot open ONNX model: "<<f<<std::endl;return false;} std::vector<char> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>()); if(bytes.empty()){std::cerr<<"ONNX model is empty: "<<f<<std::endl;return false;} Ort::SessionOptions options; options.SetIntraOpNumThreads(1); options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL); ortSession=std::make_unique<Ort::Session>(ortEnv,bytes.data(),bytes.size(),options); return true; }
  catch(const Ort::Exception& e){std::cerr<<"Zero ONNX load failed: "<<e.what()<<std::endl;ortSession.reset();return false;}
#else
  (void)f; std::cerr<<"Zero was built without ONNX Runtime support"<<std::endl; return false;
#endif
 }
 bool evaluate(const B& b,const std::vector<M>& moves,std::vector<double>& priors,double& value,std::vector<double>* rawPriors=nullptr)const{
  if(resnet&&resnet->infer(b,moves,priors,value,rawPriors))return true;
#ifdef ZERO_USE_ONNX
  if(ortSession){
   std::array<float,768> board{}; for(int sq=0;sq<64;sq++)if(b.a[sq]){int plane=(b.a[sq]>0?0:6)+std::abs(b.a[sq])-1;board[plane*64+sq]=1.0f;}
   std::array<int64_t,1> side{b.side}; std::array<float,1> materialInput{static_cast<float>(material(b))};
   std::array<int64_t,2> boardShape{1,768}; std::array<int64_t,1> scalarShape{1};
   auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
   std::vector<Ort::Value> inputs;
   inputs.push_back(Ort::Value::CreateTensor<float>(memory,board.data(),board.size(),boardShape.data(),boardShape.size()));
   inputs.push_back(Ort::Value::CreateTensor<int64_t>(memory,side.data(),side.size(),scalarShape.data(),scalarShape.size()));
   inputs.push_back(Ort::Value::CreateTensor<float>(memory,materialInput.data(),materialInput.size(),scalarShape.data(),scalarShape.size()));
   const char* inputNames[]={"board","side","material"}; const char* outputNames[]={"policy_logits","value"};
   auto outputs=ortSession->Run(Ort::RunOptions{nullptr},inputNames,inputs.data(),inputs.size(),outputNames,2);
   const float* logits=outputs[0].GetTensorData<float>(); value=outputs[1].GetTensorData<float>()[0];
   double mx=-1e100;for(M m:moves)mx=std::max(mx,double(logits[m.f*64+m.t]));
   double total=0;priors.resize(moves.size());for(std::size_t i=0;i<moves.size();i++){priors[i]=std::exp((double(logits[moves[i].f*64+moves[i].t])-mx)/2.0);total+=priors[i];}
   if(total<=0||!std::isfinite(total)){double p=moves.empty()?0:1.0/moves.size();for(double&x:priors)x=p;}else for(double&x:priors)x/=total;
   if(rawPriors)*rawPriors=priors;for(double&x:priors)x=0.90*x+0.10/(double)moves.size();
   return true;
  }
#endif
  if(moves.empty()){priors.clear();value=val(b);return true;}
  auto h=hidden(b);double mx=-1e100;for(M m:moves)mx=std::max(mx,logit(h,m));priors.resize(moves.size());double total=0;for(std::size_t i=0;i<moves.size();i++){priors[i]=std::exp((logit(h,moves[i])-mx)/2.0);total+=priors[i];}if(total<=0||!std::isfinite(total)){for(double&x:priors)x=1.0/moves.size();}else for(double&x:priors)x/=total;if(rawPriors)*rawPriors=priors;for(double&x:priors)x=0.90*x+0.10/(double)moves.size();value=val(b,h);return true;
 }
 bool load(std::string f){if(f.size()>=6&&f.substr(f.size()-6)==".pb.gz")return load_pb_gz(f);resnet.reset();std::ifstream i(f,std::ios::binary);char h[8];if(!i.read(h,8)||std::string(h,7)!="ZERONN2"||h[7]!=0)return false;i.read((char*)in.data(),sizeof(in));i.read((char*)out.data(),sizeof(out));i.read((char*)outBias.data(),sizeof(outBias));i.read((char*)hiddenBias.data(),sizeof(hiddenBias));i.read((char*)sideBias.data(),sizeof(sideBias));i.read((char*)valueWeight.data(),sizeof(valueWeight));i.read((char*)&valueBias,sizeof(valueBias));return bool(i);}
 void save(std::string f){std::ofstream o(f,std::ios::binary);o.write("ZERONN2",8);o.write((char*)in.data(),sizeof(in));o.write((char*)out.data(),sizeof(out));o.write((char*)outBias.data(),sizeof(outBias));o.write((char*)hiddenBias.data(),sizeof(hiddenBias));o.write((char*)sideBias.data(),sizeof(sideBias));o.write((char*)valueWeight.data(),sizeof(valueWeight));o.write((char*)&valueBias,sizeof(valueBias));}
};
struct N{int visits=0;double sum=0;std::vector<M>moves;std::vector<double>prior;std::vector<int>ev;std::vector<double>es;std::vector<std::unique_ptr<N>>child;bool expanded=false;};
struct Search{Net&net;int sims;std::mt19937 rng{0x5A17u};double visit(B b,N&n){if(!n.expanded){n.moves=b.legal();n.expanded=true;if(n.moves.empty())return b.check(b.side)?-1:0;double value=0;net.evaluate(b,n.moves,n.prior,value);n.ev.resize(n.moves.size());n.es.resize(n.moves.size());n.child.resize(n.moves.size());n.visits++;n.sum+=value;return value;}
 if(n.moves.empty())return b.check(b.side)?-1:0;int bi=0;double best=-1e99;std::uniform_int_distribution<int>coin(0,1);for(int i=0;i<(int)n.moves.size();i++){double q=n.ev[i]?n.es[i]/n.ev[i]:n.sum/(n.visits+1.0)-.2;double u=1.5*n.prior[i]*std::sqrt(n.visits+1.0)/(1+n.ev[i]);double score=q+u;if(score>best+1e-12){best=score;bi=i;}else if(std::abs(score-best)<=1e-12&&coin(rng))bi=i;}
 B next=b;next.play(n.moves[bi]);if(!n.child[bi])n.child[bi]=std::make_unique<N>();double v=-visit(next,*n.child[bi]);n.ev[bi]++;n.es[bi]+=v;n.visits++;n.sum+=v;return v;}
 void run(B b,N&root){for(int i=0;i<sims;i++)visit(b,root);}};
std::vector<M> principal_variation(B b,N&root,int first=-1,int limit=16){std::vector<M>pv;N*n=&root;for(int ply=0;ply<limit&&n&&!n->moves.empty();ply++){int bi=-1;if(ply==0&&first>=0)bi=first;else for(int i=0;i<(int)n->moves.size();i++)if(bi<0||n->ev[i]>n->ev[bi])bi=i;if(bi<0||n->ev[bi]==0)break;M m=n->moves[bi];pv.push_back(m);b.play(m);n=n->child[bi].get();}return pv;}
void print_root_stats(const N&root,int limit=12){
 std::vector<int>order(root.moves.size());
 for(int i=0;i<(int)order.size();i++)order[i]=i;
 std::sort(order.begin(),order.end(),[&](int a,int b){
  if(root.ev[a]!=root.ev[b])return root.ev[a]>root.ev[b];
  return root.prior[a]>root.prior[b];
 });
 std::cout<<"info string rootstats moves "<<root.moves.size()<<" total_visits "<<root.visits<<std::endl;
 int count=std::min(limit,(int)order.size());
 for(int k=0;k<count;k++){
  int i=order[k];
  double q=root.ev[i]?root.es[i]/root.ev[i]:(root.sum/(root.visits+1.0)-.2);
  double u=1.5*root.prior[i]*std::sqrt(root.visits+1.0)/(1+root.ev[i]);
  std::cout<<"info string root "<<mt(root.moves[i])
           <<" visits "<<root.ev[i]
           <<" prior "<<root.prior[i]
           <<" Q "<<q<<" U "<<u<<std::endl;
 }
}
M parse(B&b,std::string s){if(s.size()<4)return {};int f=(s[1]-'1')*8+s[0]-'a',t=(s[3]-'1')*8+s[2]-'a',p=0;if(s.size()>4){char c=std::tolower(s[4]);p=c=='n'?2:c=='b'?3:c=='r'?4:c=='q'?5:0;}for(M m:b.legal())if(m.f==f&&m.t==t&&(!p||p==m.p))return m;return {};}
std::string choose(B b,Net&net,int sims){N root;Search s{net,sims};s.run(b,root);if(root.moves.empty())return "0000";int bi=0;for(int i=1;i<(int)root.moves.size();i++)if(root.ev[i]>root.ev[bi])bi=i;return mt(root.moves[bi]);}
struct Rec{B b;std::vector<M>m;std::vector<double>t;double y;};
struct TrainStats{double policy_loss=0,value_loss=0,entropy=0;std::size_t samples=0;};
TrainStats train(Net&n,const std::vector<Rec>&d){TrainStats stats;constexpr double policyLR=.015,valueLR=.01;for(int ep=0;ep<3;ep++)for(auto&r:d){if(r.m.empty())continue;auto h=n.hidden(r.b);std::vector<double>logits(r.m.size()),pr(r.m.size());double mx=-1e9;for(int i=0;i<(int)r.m.size();i++){logits[i]=n.logit(h,r.m[i]);mx=std::max(mx,logits[i]);}double sum=0;for(int i=0;i<(int)pr.size();i++){pr[i]=std::exp(logits[i]-mx);sum+=pr[i];}for(double&x:pr)x/=sum;std::array<double,Net::H>dh{};for(int i=0;i<(int)r.m.size();i++){stats.policy_loss-=r.t[i]*std::log(std::max(pr[i],1e-12));if(pr[i]>0)stats.entropy-=pr[i]*std::log(pr[i]);double g=pr[i]-r.t[i];int k=r.m[i].f*64+r.m[i].t;n.outBias[k]-=policyLR*g;for(int j=0;j<Net::H;j++){dh[j]+=g*n.out[k*Net::H+j];n.out[k*Net::H+j]-=policyLR*g*h[j];}}double value=n.val(r.b,h),error=value-r.y;stats.value_loss+=error*error;double vg=2.0*error*(1.0-value*value);for(int j=0;j<Net::H;j++){dh[j]+=vg*n.valueWeight[j];n.valueWeight[j]-=valueLR*vg*h[j];}n.valueBias-=valueLR*vg;for(int j=0;j<Net::H;j++){double g=dh[j]*(1.0-h[j]*h[j]);n.hiddenBias[j]-=policyLR*g;n.sideBias[r.b.side*Net::H+j]-=policyLR*g;}for(int sq=0;sq<64;sq++)if(r.b.a[sq]){int f=Net::feature(r.b.a[sq],sq);for(int j=0;j<Net::H;j++){double g=dh[j]*(1.0-h[j]*h[j]);n.in[f*Net::H+j]-=policyLR*g;}}stats.samples++;}if(stats.samples){stats.policy_loss/=stats.samples;stats.value_loss/=stats.samples;stats.entropy/=stats.samples;}return stats;}
int sample_move(const N&root,int ply,std::mt19937&rng){double temperature=ply<20?1.0:0.25;std::vector<double>w(root.moves.size());double total=0;for(int i=0;i<(int)w.size();i++){double base=root.ev[i]>0?double(root.ev[i]):root.prior[i];w[i]=std::pow(std::max(base,1e-12),1.0/temperature);total+=w[i];}if(total<=0)return 0;std::discrete_distribution<int>pick(w.begin(),w.end());return pick(rng);}
int selfplay(Net&n,int games,int sims,int threads,const std::string& exportPath=""){
 const int workers=std::max(1,std::min(threads,games));
 const size_t replayLimit=50000,trainBatch=2048;
 std::vector<Rec>replay;replay.reserve(replayLimit);
 std::mt19937 rng(7);int completed=0;std::uint64_t totalPositions=0,totalSimulations=0,decisiveGames=0,drawGames=0;
 std::atomic<int> finishedGames{0};std::mutex progressMutex;
 auto started=std::chrono::steady_clock::now();
 while(completed<games){
  int wave=std::min(workers,games-completed);
  std::vector<std::vector<Rec>>results(wave);
  std::vector<std::uint64_t>plies(wave,0);std::vector<double>outcomes(wave,0.0);
  std::cout<<"Starting self-play wave: "<<completed+1<<"-"<<completed+wave<<" / "<<games<<", "<<sims<<" simulations per move"<<std::endl;
  std::vector<std::thread>pool;pool.reserve(wave);
  for(int w=0;w<wave;w++)pool.emplace_back([&,w]{
   std::mt19937 gameRng(0x5A170000u+static_cast<unsigned>(completed+w));
   B b=B::start();auto&game=results[w];std::vector<std::string>history{b.key()};double outcome=0;bool draw=false,finished=false;
   for(int ply=0;ply<120;ply++){
    N root;Search search{n,sims};search.rng.seed(gameRng());
    search.visit(b,root);
    if(!root.moves.empty()){
     std::gamma_distribution<double> gamma(0.30,1.0);std::vector<double> noise(root.prior.size());double noiseSum=0;
     for(double& x:noise){x=gamma(gameRng);noiseSum+=x;}
     if(noiseSum>0)for(std::size_t i=0;i<root.prior.size();i++)root.prior[i]=0.75*root.prior[i]+0.25*(noise[i]/noiseSum);
    }
    for(int sim=1;sim<sims;sim++)search.visit(b,root);
    if(root.moves.empty()){if(b.check(b.side))outcome=b.side==0?-1.0:1.0;else draw=true;finished=true;break;}
    Rec rec;rec.b=b;rec.m=root.moves;rec.t.resize(rec.m.size());double sum=0;
    for(int i=0;i<(int)rec.m.size();i++){rec.t[i]=root.ev[i];sum+=rec.t[i];}
    if(!sum){rec.t[0]=1.0;sum=1.0;}for(double&x:rec.t)x/=sum;
    int best=sample_move(root,ply,gameRng);
    b.play(rec.m[best]);game.push_back(std::move(rec));plies[w]++;history.push_back(b.key());
    if(std::count(history.begin(),history.end(),history.back())>=3||b.half>=100){draw=true;finished=true;break;}
   }
   if(!finished)draw=true;if(draw)outcome=0;outcomes[w]=outcome;
   for(auto&rec:game)rec.y=rec.b.side==0?outcome:-outcome;
   int done=++finishedGames;{std::lock_guard<std::mutex> lock(progressMutex);std::cout<<"Self-play game finished "<<done<<"/"<<games<<" ("<<game.size()<<" positions)"<<std::endl;}
  });
  for(auto&t:pool)t.join();for(double result:outcomes){if(result==0.0)drawGames++;else decisiveGames++;}
  std::vector<Rec>fresh;
  for(int w=0;w<wave;w++){totalPositions+=results[w].size();totalSimulations+=plies[w]*static_cast<std::uint64_t>(sims);for(auto&rec:results[w])fresh.push_back(std::move(rec));}
  if(!exportPath.empty()){
   std::ofstream out(exportPath,std::ios::app);
   if(!out){std::cerr<<"Cannot append self-play dataset: "<<exportPath<<std::endl;return static_cast<int>(totalPositions);}
   out<<std::setprecision(9);
   for(const auto&rec:fresh){
    out<<'{'<<char(34)<<"board"<<char(34)<<":[";
    for(int i=0;i<64;i++){if(i)out<<",";out<<rec.b.a[i];}
    out<<"],"<<char(34)<<"side"<<char(34)<<":"<<rec.b.side
       <<","<<char(34)<<"material"<<char(34)<<":"<<n.material(rec.b)
       <<","<<char(34)<<"moves"<<char(34)<<":[";
    for(std::size_t i=0;i<rec.m.size();i++){if(i)out<<",";out<<(rec.m[i].f*64+rec.m[i].t);}
    out<<"],"<<char(34)<<"policy"<<char(34)<<":[";
    for(std::size_t i=0;i<rec.t.size();i++){if(i)out<<",";out<<rec.t[i];}
    out<<"],"<<char(34)<<"value"<<char(34)<<":"<<rec.y<<"}"<<'\n';
   }
  }
  TrainStats ts;
  std::vector<Rec>batch;
  if(exportPath.empty()){
   if(fresh.size()>=replayLimit)replay.clear();
   else if(replay.size()+fresh.size()>replayLimit)replay.erase(replay.begin(),replay.begin()+(replay.size()+fresh.size()-replayLimit));
   for(auto&rec:fresh)replay.push_back(std::move(rec));
   batch=replay;std::shuffle(batch.begin(),batch.end(),rng);if(batch.size()>trainBatch)batch.resize(trainBatch);
   ts=train(n,batch);n.save("zero.nn");
  }
  completed+=wave;
  double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
  double gps=elapsed>0?completed/elapsed:0,pps=elapsed>0?totalPositions/elapsed:0,sps=elapsed>0?totalSimulations/elapsed:0;
  std::cout<<"selfplay "<<completed<<"/"<<games<<" workers "<<workers
           <<" fresh_positions "<<fresh.size()<<" replay "<<replay.size()
           <<" train_batch "<<batch.size()<<" decisive_games "<<decisiveGames<<" draw_games "<<drawGames<<" policy_loss "<<ts.policy_loss<<" value_loss "<<ts.value_loss<<" policy_entropy "<<ts.entropy<<" games_per_sec "<<gps
           <<" positions_per_sec "<<pps<<" simulations_per_sec "<<sps
           <<" elapsed_sec "<<elapsed<<std::endl;
 }
 return static_cast<int>(totalPositions);
}
}
int main(int argc,char**argv){using namespace z;if(argc>1&&std::string(argv[1])=="--perft"){int d=argc>2?std::atoi(argv[2]):3;std::cout<<perft(B::start(),d)<<"\n";return 0;}Net net;bool modelLoaded=net.load("zero-resnet.pb.gz");if(!modelLoaded)modelLoaded=net.load("zero.nn");if(argc>1&&std::string(argv[1])=="--selfplay-export"){std::cerr<<"Zero checkpoint: "<<(modelLoaded?"loaded zero.nn":"fresh initialization (no valid zero.nn)")<<"\\n";int g=argc>2?std::atoi(argv[2]):4,s=argc>3?std::atoi(argv[3]):64,t=argc>4?std::atoi(argv[4]):std::max(1,(int)std::thread::hardware_concurrency()/2);std::string path=argc>5?argv[5]:"zero-selfplay.jsonl";std::cout<<"exported positions "<<selfplay(net,std::max(1,g),std::max(8,s),std::max(1,t),path)<<" to "<<path<<"\\n";return 0;}if(argc>1&&std::string(argv[1])=="--selfplay"){std::cerr<<"Zero checkpoint: "<<(modelLoaded?"loaded zero.nn":"fresh initialization (no valid zero.nn)")<<"\n";int g=argc>2?std::atoi(argv[2]):4,s=argc>3?std::atoi(argv[3]):64,t=argc>4?std::atoi(argv[4]):std::max(1,(int)std::thread::hardware_concurrency()/2);std::cout<<"trained positions "<<selfplay(net,std::max(1,g),std::max(8,s),std::max(1,t))<<"\n";return 0;}
 B b=B::start();std::string line,t;int sims=160;while(std::getline(std::cin,line)){
 std::istringstream in(line);in>>t;
 if(t=="uci")std::cout<<"id name Zero Independent PUCT 0.1\nid author StockZero\noption name Simulations type spin default 160 min 1 max 100000\noption name ModelFile type string default zero-resnet.pb.gz\nuciok\n";
 else if(t=="isready")std::cout<<"readyok\n";
 else if(t=="quit")break;
 else if(t=="ucinewgame")b=B::start();
 else if(t=="setoption"){std::string w,name,val;in>>w;while(in>>w&&w!="value")name+=(name.empty()?"":" ")+w;in>>val;if(name=="Simulations")sims=std::max(1,std::atoi(val.c_str()));if(name=="ModelFile"){if(val.size()>=5&&val.substr(val.size()-5)==".onnx")net.load_onnx(val);else net.load(val);}}
 else if(t=="position"){std::string kind;in>>kind;if(kind=="startpos")b=B::start();else if(kind=="fen"){std::string f,w;for(int i=0;i<6&&in>>w;i++){if(i)f+=' ';f+=w;}b.fen(f);}std::string moves;if(in>>moves&&moves=="moves"){while(in>>moves){M m=parse(b,moves);if(m.f>=0)b.play(m);}}}
 else if(t=="d")display(b);
 else if(t=="go"){
  int requestedDepth=0,movetime=-1,wtime=-1,btime=-1,winc=0,binc=0,movestogo=30;
  std::string w;
  while(in>>w){
   if(w=="movetime")in>>movetime;
   else if(w=="depth")in>>requestedDepth;
   else if(w=="wtime")in>>wtime;
   else if(w=="btime")in>>btime;
   else if(w=="winc")in>>winc;
   else if(w=="binc")in>>binc;
   else if(w=="movestogo")in>>movestogo;
  }
  bool timed=false;int budgetMs=0;int targetSims=sims;
  if(movetime>=0){timed=true;budgetMs=std::max(5,movetime-std::min(50,movetime/10));}
  else if(requestedDepth<=0&&(wtime>=0||btime>=0)){
   int remaining=b.side==0?wtime:btime;
   int increment=b.side==0?winc:binc;
   if(remaining>=0){
    int mtg=std::max(1,movestogo);
    long long allocation=remaining/mtg+static_cast<long long>(increment)*8/10;
    int reserve=std::max(100,remaining/20);
    allocation=std::min(allocation,std::max(5LL,static_cast<long long>(remaining-reserve)));
    allocation=std::min(allocation,60000LL);
    budgetMs=static_cast<int>(std::max(5LL,allocation));
    timed=true;
   }
  }
  if(!timed&&requestedDepth>0)targetSims=std::max(8,requestedDepth*32);
  if(timed)std::cout<<"info string Zero time budget "<<budgetMs<<" ms\n";
  N root;Search search{net,targetSims};int reported=0;
  auto report=[&](int done){if(root.moves.empty())return;int bi=0;for(int j=1;j<(int)root.moves.size();j++)if(root.ev[j]>root.ev[bi])bi=j;double value=root.visits?root.sum/root.visits:0.0;int cp=(int)std::lround(value*1000.0);auto pv=principal_variation(b,root,bi);std::cout<<"info nodes "<<done<<" score cp "<<cp;if(!pv.empty()){std::cout<<" pv";for(M m:pv)std::cout<<" "<<mt(m);}std::cout<<std::endl;std::cout<<"info string PUCT simulation milestone "<<done<<std::endl;};
  auto started=std::chrono::steady_clock::now();
  auto deadline=started+std::chrono::milliseconds(budgetMs);
  int done=0;
  while(timed?std::chrono::steady_clock::now()<deadline:done<targetSims){
   search.visit(b,root);done++;
   if(done%32==0){report(done);reported=done;}
  }
  if(reported<done)report(done);
  if(root.moves.empty()){std::cout<<"bestmove 0000"<<std::endl;continue;}
  int bi=0;for(int i=1;i<(int)root.moves.size();i++)if(root.ev[i]>root.ev[bi])bi=i;
  std::vector<double> rawPriors,blendedPriors;double rawValue=0;net.evaluate(b,root.moves,blendedPriors,rawValue,&rawPriors);
  std::vector<int> rawOrder(root.moves.size());for(int i=0;i<(int)rawOrder.size();i++)rawOrder[i]=i;
  std::sort(rawOrder.begin(),rawOrder.end(),[&](int a,int c){return rawPriors[a]>rawPriors[c];});
  double rawEntropy=0,rawMax=0;for(double p:rawPriors){if(p>0)rawEntropy-=p*std::log(p);rawMax=std::max(rawMax,p);}
  std::cout<<"info string raw_policy max "<<rawMax<<" entropy "<<rawEntropy<<" effective_moves "<<std::exp(rawEntropy)<<" value "<<rawValue<<std::endl;
  for(int k=0;k<std::min(8,(int)rawOrder.size());k++){int i=rawOrder[k];std::cout<<"info string raw_prior "<<mt(root.moves[i])<<" p "<<rawPriors[i]<<std::endl;}
  print_root_stats(root,12);
  std::cout<<"info string PUCT simulations "<<done<<"\n";
  if(requestedDepth>0&&!timed)std::cout<<"info string requested depth "<<requestedDepth<<" mapped to "<<done<<" PUCT simulations\n";
  std::cout<<"bestmove "<<mt(root.moves[bi])<<"\n";
 }
 }return 0;}
