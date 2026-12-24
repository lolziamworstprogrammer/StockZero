#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>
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
};
std::uint64_t perft(B b,int depth){if(depth==0)return 1;std::uint64_t n=0;for(M m:b.legal()){B x=b;x.play(m);n+=perft(x,depth-1);}return n;}
struct Net{std::array<double,4096>p{};std::array<double,768>v{};double bias=0;Net(){v.fill(.0001);}double val(const B&b)const{double x=bias;for(int s=0;s<64;s++)if(b.a[s])x+=v[((b.a[s]>0?0:6)+std::abs(b.a[s])-1)*64+s]*(b.side? -1:1);return std::tanh(x);}double logit(M m)const{return p[m.f*64+m.t];}bool load(std::string f){std::ifstream i(f,std::ios::binary);char h[8];if(!i.read(h,8)||std::string(h,7)!="ZERONN1")return false;i.read((char*)p.data(),sizeof(p));i.read((char*)v.data(),sizeof(v));i.read((char*)&bias,sizeof(bias));return bool(i);}void save(std::string f){std::ofstream o(f,std::ios::binary);o.write("ZERONN1",8);o.write((char*)p.data(),sizeof(p));o.write((char*)v.data(),sizeof(v));o.write((char*)&bias,sizeof(bias));}};
struct N{int visits=0;double sum=0;std::vector<M>moves;std::vector<double>prior;std::vector<int>ev;std::vector<double>es;std::vector<std::unique_ptr<N>>child;bool expanded=false;};
struct Search{Net&net;int sims;double visit(B b,N&n){if(!n.expanded){n.moves=b.legal();n.expanded=true;if(n.moves.empty())return b.check(b.side)?-1:0;double mx=-1e9;for(M m:n.moves)mx=std::max(mx,net.logit(m));double z=0;for(M m:n.moves){double x=std::exp(net.logit(m)-mx);n.prior.push_back(x);z+=x;}for(double&x:n.prior)x/=z;n.ev.resize(n.moves.size());n.es.resize(n.moves.size());n.child.resize(n.moves.size());return net.val(b);}
 if(n.moves.empty())return b.check(b.side)?-1:0;int bi=0;double best=-1e99;for(int i=0;i<(int)n.moves.size();i++){double q=n.ev[i]?n.es[i]/n.ev[i]:n.sum/(n.visits+1.0)-.2;double u=1.5*n.prior[i]*std::sqrt(n.visits+1.0)/(1+n.ev[i]);if(q+u>best){best=q+u;bi=i;}}
 B next=b;next.play(n.moves[bi]);if(!n.child[bi])n.child[bi]=std::make_unique<N>();double v=-visit(next,*n.child[bi]);n.ev[bi]++;n.es[bi]+=v;n.visits++;n.sum+=v;return v;}
 void run(B b,N&root){for(int i=0;i<sims;i++)visit(b,root);}};
M parse(B&b,std::string s){if(s.size()<4)return {};int f=(s[1]-'1')*8+s[0]-'a',t=(s[3]-'1')*8+s[2]-'a',p=0;if(s.size()>4){char c=std::tolower(s[4]);p=c=='n'?2:c=='b'?3:c=='r'?4:c=='q'?5:0;}for(M m:b.legal())if(m.f==f&&m.t==t&&(!p||p==m.p))return m;return {};}
std::string choose(B b,Net&net,int sims){N root;Search s{net,sims};s.run(b,root);if(root.moves.empty())return "0000";int bi=0;for(int i=1;i<(int)root.moves.size();i++)if(root.ev[i]>root.ev[bi])bi=i;return mt(root.moves[bi]);}
struct Rec{B b;std::vector<M>m;std::vector<double>t;double y;};
void train(Net&n,const std::vector<Rec>&d){for(int ep=0;ep<3;ep++)for(auto&r:d){if(r.m.empty())continue;double mx=-1e9;for(M m:r.m)mx=std::max(mx,n.logit(m));double sum=0;std::vector<double>pr;for(M m:r.m){pr.push_back(std::exp(n.logit(m)-mx));sum+=pr.back();}for(double&x:pr)x/=sum;for(int i=0;i<(int)r.m.size();i++)n.p[r.m[i].f*64+r.m[i].t]-=.002*(pr[i]-r.t[i]);double e=(n.val(r.b)-r.y)*.002;for(int s=0;s<64;s++)if(r.b.a[s])n.v[((r.b.a[s]>0?0:6)+std::abs(r.b.a[s])-1)*64+s]-=e*(r.b.side?-1:1)*(1-n.val(r.b)*n.val(r.b));n.bias-=e;}}
int selfplay(Net&n,int games,int sims){std::mt19937 rng(7);std::vector<Rec>all;for(int g=0;g<games;g++){B b=B::start();std::vector<Rec>game;for(int ply=0;ply<120;ply++){N root;Search s{n,sims};s.run(b,root);if(root.moves.empty())break;Rec r;r.b=b;r.m=root.moves;r.t.resize(r.m.size());double sum=0;for(int i=0;i<(int)r.m.size();i++){r.t[i]=root.ev[i];sum+=r.t[i];}if(!sum){r.t[0]=sum=1;}for(double&x:r.t)x/=sum;int best=0;for(int i=1;i<(int)r.m.size();i++)if(root.ev[i]>root.ev[best])best=i;b.play(r.m[best]);game.push_back(std::move(r));if(b.half>=100)break;}double outcome=0;auto lm=b.legal();if(lm.empty()&&b.check(b.side))outcome=b.side==0?-1:1;for(auto&r:game){r.y=r.b.side==0?outcome:-outcome;all.push_back(std::move(r));}std::cout<<"selfplay "<<g+1<<"/"<<games<<"\n";}train(n,all);n.save("zero.nn");return (int)all.size();}
}
int main(int argc,char**argv){using namespace z;if(argc>1&&std::string(argv[1])=="--perft"){int d=argc>2?std::atoi(argv[2]):3;std::cout<<perft(B::start(),d)<<"\\n";return 0;}Net net;net.load("zero.nn");if(argc>1&&std::string(argv[1])=="--selfplay"){int g=argc>2?std::atoi(argv[2]):4,s=argc>3?std::atoi(argv[3]):64;std::cout<<"trained positions "<<selfplay(net,std::max(1,g),std::max(8,s))<<"\n";return 0;}
 B b=B::start();std::string line,t;int sims=160;while(std::getline(std::cin,line)){std::istringstream in(line);in>>t;if(t=="uci")std::cout<<"id name Zero Independent PUCT 0.1\nid author StockZero\noption name Simulations type spin default 160 min 1 max 100000\noption name ModelFile type string default zero.nn\nuciok\n";else if(t=="isready")std::cout<<"readyok\n";else if(t=="quit")break;else if(t=="ucinewgame")b=B::start();else if(t=="setoption"){std::string w,name,val;in>>w;while(in>>w&&w!="value")name+=(name.empty()?"":" ")+w;in>>val;if(name=="Simulations")sims=std::max(1,std::atoi(val.c_str()));if(name=="ModelFile")net.load(val);}else if(t=="position"){std::string kind;in>>kind;if(kind=="startpos")b=B::start();else if(kind=="fen"){std::string f,w;for(int i=0;i<6&&in>>w;i++){if(i)f+=' ';f+=w;}b.fen(f);}std::string moves;if(in>>moves&&moves=="moves"){while(in>>moves){M m=parse(b,moves);if(m.f>=0)b.play(m);}}}else if(t=="go"){std::string w;while(in>>w)if(w=="movetime"){int ms;in>>ms;sims=std::max(8,ms*2);}else if(w=="depth"){int d;in>>d;sims=std::max(8,d*32);}std::cout<<"info string PUCT simulations "<<sims<<"\nbestmove "<<choose(b,net,sims)<<"\n";}}return 0;}
