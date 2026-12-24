#include <stdint.h>
void ranker(unsigned char *a,int n,unsigned char *r,unsigned char *ctx){
 unsigned char list[256][256];
 for(int i=0;i<n;i++)for(int j=0;j<n;j++)list[i][j]=(j==0?i:j==i?0:j);
 for(int i=0;i<76800;i++){
 int l=i?a[i-1]:0,u=i>=320?a[i-320]:0,d=i>320?a[i-321]:0,t=i>=640?a[i-640]:0,w=i>1?a[i-2]:0;
 int pred=(l==d)?u:l;
 int h=l==u?(l==d?0:1):l==d?2:u==d?3:4;
 ctx[i]=h*4+(w==l)*2+(t==u);
 unsigned char *q=list[pred],x=a[i];
 int j=0;
 while(q[j]!=x)j++;
 r[i]=j;
 if(j>1){for(;j>1;j--)q[j]=q[j-1];q[1]=x;}
 }
}
void choose(unsigned char *a,int *rgb,int *pal,int factor){
 for(int i=0;i<76800;i++){
 int l=i?a[i-1]:0,u=i>=320?a[i-320]:0,d=i>320?a[i-321]:0;
 int pred=(l==d)?u:l;
 int best=9999,j=a[i];
 for(int k=0;k<3;k++){
 int v=k==0?a[i]:k==1?u:l;
 int e=0;
 for(int t=0;t<3;t++){int x=rgb[i*3+t]-pal[v*3+t];e+=x*x;}
 e=100*e-(v==pred?(l==u?9:5):v==l||v==u?4:0)*factor;
 if(e<best){best=e;j=v;}
 }
 a[i]=j;
 }
}
