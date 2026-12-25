package dev.inkcard.link;

import java.util.Arrays;

/** Small native preview of IGP2 engine 1. Directions start at north, clockwise. */
final class Ridge {
    static final int PLAY=0,WON=1,BLOCKED=2;
    final byte[] cells;
    final int seed,moves,score,spawn,state;

    Ridge(byte[] module,int room,int random){
        int start=48+room*20;
        cells=Arrays.copyOfRange(module,start,start+16);
        seed=module[start+16]!=0||random==0?413:random;
        moves=score=0;spawn=-1;state=PLAY;
    }
    private Ridge(byte[] grid,int random,int turns,int points,int fresh,int result){
        cells=grid;seed=random;moves=turns;score=points;spawn=fresh;state=result;
    }
    static int random(int s){
        s^=s<<13;s^=s>>>17;return s^(s<<5);
    }
    int next(){return (seed&0xffffffffL)%5==0?2:1;}
    static int status(byte[] grid){
        boolean possible=false;
        for(int i=0;i<16;i++){
            byte n=grid[i];
            if(n==10)return WON;
            if(n==0||i%4<3&&n==grid[i+1]||i<12&&n==grid[i+4])possible=true;
        }
        return possible?PLAY:BLOCKED;
    }
    static int at(int dir,int k,int i){
        switch(dir){
            case 0:return k+4*i;
            case 1:return 4*k+3-i;
            case 2:return k+12-4*i;
            default:return 4*k+i;
        }
    }
    Ridge slide(int dir){
        if(dir<0||dir>3||state!=PLAY)return this;
        byte[] grid=new byte[16];
        int[] free=new int[4];
        int count=0,points=score;
        for(int k=0;k<4;k++){
            int n=0;
            boolean merged=false,changed=false;
            for(int i=0;i<4;i++){
                byte v=cells[at(dir,k,i)];
                if(v==0)continue;
                if(n>0&&!merged&&v==grid[at(dir,k,n-1)]){
                    grid[at(dir,k,n-1)]++;
                    points+=1<<(v+1);
                    merged=true;
                }else{
                    grid[at(dir,k,n++)]=v;
                    merged=false;
                }
            }
            for(int i=0;i<4;i++){
                int j=at(dir,k,i);
                if(cells[j]!=grid[j])changed=true;
            }
            if(changed)free[count++]=at(dir,k,3);
        }
        if(count==0)return this;
        if(status(grid)==WON)return new Ridge(grid,seed,moves+1,points,-1,WON);
        int first=random(seed),p=free[(int)((first&0xffffffffL)%count)];
        grid[p]=(byte)next();
        return new Ridge(grid,random(first),moves+1,points,p,status(grid));
    }
}