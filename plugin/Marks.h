#pragma once
inline bool validMarks(int a,int b,int c,int d){
    if(a<0||b<0||c<0||d<0)return false;
    if(a>=b||c>=d)return false;
    if(b>6000||d>6000)return false;
    if(b-a<20||d-c<20)return false;
    if(a<d&&c<b)return false;
    return true;
}
