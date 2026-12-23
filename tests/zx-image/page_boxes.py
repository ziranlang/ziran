#!/usr/bin/env python3
"""Positions, sizes and scrolling of the elements of a page."""
from js_json_adapter import run

EXPECTED = r'''<div id=b style='margin:20px'><div id=c style='margin:30px;height:10px'></div></div><div id=d style='height:5px'></div>
  b: 20,30,760,10 | 20,30,760,10,BODY | 0,0,760,10 | 760,10 | 760px 10px 20px auto
  c: 50,30,700,10 | 50,30,700,10,BODY | 0,0,700,10 | 700,10 | 700px 10px 30px auto
  d: 0,70,800,5 | 0,70,800,5,BODY | 0,0,800,5 | 800,5 | 800px 5px 0px auto
<div id=b style='height:10px;margin-bottom:20px'></div><div id=c style='margin-top:-5px;height:10px'></div>
  b: 0,0,800,10 | 0,0,800,10,BODY | 0,0,800,10 | 800,10 | 800px 10px 0px auto
  c: 0,25,800,10 | 0,25,800,10,BODY | 0,0,800,10 | 800,10 | 800px 10px 0px auto
<div id=b style='overflow:hidden'><div id=c style='margin:15px;height:10px'></div></div>
  b: 0,0,800,40 | 0,0,800,40,BODY | 0,0,800,40 | 800,40 | 800px 40px 0px auto
  c: 15,15,770,10 | 15,15,770,10,BODY | 0,0,770,10 | 770,10 | 770px 10px 15px auto
<div id=b style='border:1px solid;padding:3px;width:50%'><div id=c style='width:50%;padding:10%;height:5px'></div></div>
  b: 0,0,408,93 | 0,0,408,93,BODY | 1,1,406,91 | 406,91 | 400px 85px 0px auto
  c: 4,4,280,85 | 4,4,280,85,BODY | 0,0,280,85 | 280,85 | 200px 5px 0px auto
<div id=b style='width:200px;height:100px;position:relative;border:5px solid'><div id=c style='position:absolute;right:0;bottom:0;width:20px;height:10px'></div><div id=d style='position:absolute;inset:10px'></div></div>
  b: 0,0,210,110 | 0,0,210,110,BODY | 5,5,200,100 | 200,100 | 200px 100px 0px 0px
  c: 185,95,20,10 | 180,90,20,10,b | 0,0,20,10 | 20,10 | 20px 10px 0px 180px
  d: 15,15,180,80 | 10,10,180,80,b | 0,0,180,80 | 180,80 | 180px 80px 0px 10px
<div id=b style='width:200px;height:100px;position:relative;padding:7px'><div id=c style='position:absolute;width:20px;height:10px;margin:3px'></div><div id=d style='position:relative;left:10px;top:-4px;height:8px'></div></div>
  b: 0,0,214,114 | 0,0,214,114,BODY | 0,0,214,114 | 217,114 | 200px 100px 0px 0px
  c: 10,10,20,10 | 10,10,20,10,b | 0,0,20,10 | 20,10 | 20px 10px 3px 7px
  d: 17,3,200,8 | 17,3,200,8,b | 0,0,200,8 | 200,8 | 200px 8px 0px 10px
<div id=b style='width:200px;height:100px;position:relative'><div id=c style='position:absolute;inset:0;margin:auto;width:50px;height:40px'></div><div id=d style='position:absolute;left:50%;top:50%;width:10px;height:10px;margin:-5px 0 0 -5px'></div></div>
  b: 0,0,200,100 | 0,0,200,100,BODY | 0,0,200,100 | 200,100 | 200px 100px 0px 0px
  c: 75,30,50,40 | 75,30,50,40,b | 0,0,50,40 | 50,40 | 50px 40px 75px 0px
  d: 95,45,10,10 | 95,45,10,10,b | 0,0,10,10 | 10,10 | 10px 10px -5px 100px
<div id=b style='display:flex;width:300px'><div id=c style='width:50px;height:20px'></div><div id=d style='flex:1;height:40px'></div><div id=e style='flex:2 1 30px'></div></div>
  b: 0,0,300,40 | 0,0,300,40,BODY | 0,0,300,40 | 300,40 | 300px 40px 0px auto
  c: 0,0,50,20 | 0,0,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  d: 50,0,73.328125,40 | 50,0,73,40,BODY | 0,0,73,40 | 73,40 | 73.3281px 40px 0px auto
  e: 123.328125,0,176.671875,40 | 123,0,177,40,BODY | 0,0,177,40 | 177,40 | 176.672px 40px 0px auto
<div id=b style='display:flex;width:300px;height:100px;align-items:center;justify-content:space-between'><div id=c style='width:50px;height:20px'></div><div id=d style='width:50px;height:40px'></div></div>
  b: 0,0,300,100 | 0,0,300,100,BODY | 0,0,300,100 | 300,100 | 300px 100px 0px auto
  c: 0,40,50,20 | 0,40,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  d: 250,30,50,40 | 250,30,50,40,BODY | 0,0,50,40 | 50,40 | 50px 40px 0px auto
<div id=b style='display:flex;width:300px;justify-content:center;gap:10px;padding:5px'><div id=c style='width:50px;height:20px;margin:2px'></div><div id=d style='width:50px;height:40px'></div></div>
  b: 0,0,310,50 | 0,0,310,50,BODY | 0,0,310,50 | 310,50 | 300px 40px 0px auto
  c: 100,7,50,20 | 100,7,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 2px auto
  d: 162,5,50,40 | 162,5,50,40,BODY | 0,0,50,40 | 50,40 | 50px 40px 0px auto
<div id=b style='display:flex;flex-direction:column;width:300px;height:200px;gap:4px'><div id=c style='height:20px'></div><div id=d style='flex:1'></div><div id=e style='height:30px;align-self:flex-end;width:40px'></div></div>
  b: 0,0,300,200 | 0,0,300,200,BODY | 0,0,300,200 | 300,200 | 300px 200px 0px auto
  c: 0,0,300,20 | 0,0,300,20,BODY | 0,0,300,20 | 300,20 | 300px 20px 0px auto
  d: 0,24,300,142 | 0,24,300,142,BODY | 0,0,300,142 | 300,142 | 300px 142px 0px auto
  e: 260,170,40,30 | 260,170,40,30,BODY | 0,0,40,30 | 40,30 | 40px 30px 0px auto
<div id=b style='display:flex;width:100px'><div id=c style='width:100px;height:9px'></div><div id=d style='width:300px'></div></div>
  b: 0,0,100,9 | 0,0,100,9,BODY | 0,0,100,9 | 100,9 | 100px 9px 0px auto
  c: 0,0,25,9 | 0,0,25,9,BODY | 0,0,25,9 | 25,9 | 25px 9px 0px auto
  d: 25,0,75,9 | 25,0,75,9,BODY | 0,0,75,9 | 75,9 | 75px 9px 0px auto
<div id=b style='display:flex;width:300px;flex-wrap:wrap'><div id=c style='width:200px;height:20px'></div><div id=d style='width:200px;height:20px'></div><div id=e style='flex:1;height:5px'></div></div>
  b: 0,0,300,40 | 0,0,300,40,BODY | 0,0,300,40 | 300,40 | 300px 40px 0px auto
  c: 0,0,200,20 | 0,0,200,20,BODY | 0,0,200,20 | 200,20 | 200px 20px 0px auto
  d: 0,20,200,20 | 0,20,200,20,BODY | 0,0,200,20 | 200,20 | 200px 20px 0px auto
  e: 200,20,100,5 | 200,20,100,5,BODY | 0,0,100,5 | 100,5 | 100px 5px 0px auto
<div id=b style='display:flex;flex-direction:row-reverse;width:300px'><div id=c style='width:50px;height:20px'></div><div id=d style='width:60px;height:20px;margin-right:auto'></div></div>
  b: 0,0,300,20 | 0,0,300,20,BODY | 0,0,300,20 | 300,20 | 300px 20px 0px auto
  c: 250,0,50,20 | 250,0,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  d: 0,0,60,20 | 0,0,60,20,BODY | 0,0,60,20 | 60,20 | 60px 20px 0px auto
<div id=b><span id=c style='display:inline-block;width:30px;height:20px'></span><span id=d style='display:inline-block;width:30px;height:40px'></span></div>
  b: 0,0,800,43 | 0,0,800,43,BODY | 0,0,800,43 | 800,43 | 800px 43px 0px auto
  c: 0,20,30,20 | 0,20,30,20,BODY | 0,0,30,20 | 30,20 | 30px 20px 0px auto
  d: 30,0,30,40 | 30,0,30,40,BODY | 0,0,30,40 | 30,40 | 30px 40px 0px auto
<div id=b style='width:100px'><span id=c style='display:inline-block;width:60px;height:20px'></span><span id=d style='display:inline-block;width:60px;height:40px'></span></div>
  b: 0,0,100,66 | 0,0,100,66,BODY | 0,0,100,66 | 100,66 | 100px 66px 0px auto
  c: 0,0,60,20 | 0,0,60,20,BODY | 0,0,60,20 | 60,20 | 60px 20px 0px auto
  d: 0,23,60,40 | 0,23,60,40,BODY | 0,0,60,40 | 60,40 | 60px 40px 0px auto
<div id=b style='text-align:right;width:200px'><span id=c style='display:inline-block;width:60px;height:20px;vertical-align:top'></span></div>
  b: 0,0,200,20 | 0,0,200,20,BODY | 0,0,200,20 | 200,20 | 200px 20px 0px auto
  c: 140,0,60,20 | 140,0,60,20,BODY | 0,0,60,20 | 60,20 | 60px 20px 0px auto
<div id=b style='text-align:center;width:200px'><img id=c width=60 height=20 style='vertical-align:top'></div>
  b: 0,0,200,20 | 0,0,200,20,BODY | 0,0,200,20 | 200,20 | 200px 20px 0px auto
  c: 70,0,60,20 | 70,0,60,20,BODY | 0,0,60,20 | 60,20 | 60px 20px 0px auto
<div id=b style='width:200px;height:50px;overflow:auto'><div id=c style='height:300px;width:20px'></div></div>
  b: 0,0,200,50 | 0,0,200,50,BODY | 0,0,200,50 | 200,300 | 200px 50px 0px auto
  c: 0,0,20,300 | 0,0,20,300,BODY | 0,0,20,300 | 20,300 | 20px 300px 0px auto
<div id=b style='box-sizing:border-box;width:100px;height:40px;padding:10px;border:5px solid'><div id=c style='height:100%'></div></div>
  b: 0,0,100,40 | 0,0,100,40,BODY | 5,5,90,30 | 90,30 | 100px 40px 0px auto
  c: 15,15,70,10 | 15,15,70,10,BODY | 0,0,70,10 | 70,10 | 70px 10px 0px auto
<div id=b style='max-width:100px;min-height:30px'><div id=c style='width:150%;height:10px'></div></div>
  b: 0,0,100,30 | 0,0,100,30,BODY | 0,0,100,30 | 150,30 | 100px 30px 0px auto
  c: 0,0,150,10 | 0,0,150,10,BODY | 0,0,150,10 | 150,10 | 150px 10px 0px auto
<div id=b style='margin:0 auto;width:100px;height:5px'></div><div id=c style='margin-left:auto;width:100px;height:5px'></div>
  b: 350,0,100,5 | 350,0,100,5,BODY | 0,0,100,5 | 100,5 | 100px 5px 350px auto
  c: 700,5,100,5 | 700,5,100,5,BODY | 0,0,100,5 | 100,5 | 100px 5px 700px auto
<div id=b style='display:none'><div id=c></div></div><div id=d style='visibility:hidden;height:4px'></div>
  b: 0,0,0,0 | 0,0,0,0, | 0,0,0,0 | 0,0 | auto auto 0px auto
  c: 0,0,0,0 | 0,0,0,0, | 0,0,0,0 | 0,0 | auto auto 0px auto
  d: 0,0,800,4 | 0,0,800,4,BODY | 0,0,800,4 | 800,4 | 800px 4px 0px auto
<table id=b style='border-collapse:collapse'><tr id=c><td id=d style='width:50px;height:20px;padding:0'></td><td id=e style='width:70px;padding:0'></td></tr></table>
  b: 0,0,120,20 | 0,0,120,20,BODY | 0,0,120,20 | 120,20 | 120px 20px 0px auto
  c: 0,0,120,20 | 0,0,120,20,b | 0,0,120,20 | 120,20 | 120px 20px 0px auto
  d: 0,0,50,20 | 0,0,50,20,b | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  e: 50,0,70,20 | 50,0,70,20,b | 0,0,70,20 | 70,20 | 70px 20px 0px auto
<div id=b style='float:left;width:50px;height:20px'></div><div id=c style='float:right;width:50px;height:20px'></div><div id=d style='clear:both;height:3px'></div>
  b: 0,0,50,20 | 0,0,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  c: 750,0,50,20 | 750,0,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
  d: 0,20,800,3 | 0,20,800,3,BODY | 0,0,800,3 | 800,3 | 800px 3px 0px auto
<div id=b style='display:grid;grid-template-columns:100px 1fr;width:300px;gap:10px'><div id=c style='height:20px'></div><div id=d></div><div id=e style='height:7px'></div></div>
  b: 0,0,300,37 | 0,0,300,37,BODY | 0,0,300,37 | 300,37 | 300px 37px 0px auto
  c: 0,0,100,20 | 0,0,100,20,BODY | 0,0,100,20 | 100,20 | 100px 20px 0px auto
  d: 110,0,190,20 | 110,0,190,20,BODY | 0,0,190,20 | 190,20 | 190px 20px 0px auto
  e: 0,30,100,7 | 0,30,100,7,BODY | 0,0,100,7 | 100,7 | 100px 7px 0px auto
<div id=b style='display:grid;grid-template-columns:repeat(3,1fr);width:300px'><div id=c style='height:20px'></div><div id=d></div><div id=e></div></div>
  b: 0,0,300,20 | 0,0,300,20,BODY | 0,0,300,20 | 300,20 | 300px 20px 0px auto
  c: 0,0,100,20 | 0,0,100,20,BODY | 0,0,100,20 | 100,20 | 100px 20px 0px auto
  d: 100,0,100,20 | 100,0,100,20,BODY | 0,0,100,20 | 100,20 | 100px 20px 0px auto
  e: 200,0,100,20 | 200,0,100,20,BODY | 0,0,100,20 | 100,20 | 100px 20px 0px auto
<div id=b style='width:33.33%;height:10.5px'><div id=c style='width:33.33%;height:3.3px'></div></div>
  b: 0,0,266.625,10.5 | 0,0,267,11,BODY | 0,0,267,11 | 267,11 | 266.625px 10.5px 0px auto
  c: 0,0,88.859375,3.296875 | 0,0,89,3,BODY | 0,0,89,3 | 89,3 | 88.8594px 3.29688px 0px auto
<div id=b style='width:10em;height:2rem;padding:1ex;font-size:20px'></div>
  b: 0,0,218,50 | 0,0,218,50,BODY | 0,0,218,50 | 218,50 | 200px 32px 0px auto
<div id=b style='width:calc(100% - 50px);height:calc(10px * 2);margin-left:calc(10px + 5%)'></div>
  b: 50,0,750,20 | 50,0,750,20,BODY | 0,0,750,20 | 750,20 | 750px 20px 50px auto
<div id=b style='aspect-ratio:2/1;width:100px'></div>
  b: 0,0,100,50 | 0,0,100,50,BODY | 0,0,100,50 | 100,50 | 100px 50px 0px auto
<div id=b style='width:100px;height:100px;border:3px solid;position:relative'><div id=c style='margin:10px;position:relative;height:20px;border:2px solid'><div id=d style='height:5px;margin:4px'></div></div></div>
  b: 0,0,106,106 | 0,0,106,106,BODY | 3,3,100,100 | 100,100 | 100px 100px 0px 0px
  c: 13,13,80,24 | 10,10,80,24,b | 2,2,76,20 | 76,20 | 76px 20px 10px 0px
  d: 19,19,68,5 | 4,4,68,5,c | 0,0,68,5 | 68,5 | 68px 5px 4px auto
<div id=b style='display:inline-block;height:10px;width:10px'></div><div id=c style='display:inline-flex;height:10px'><i id=d style='width:12px'></i></div>
  b: 0,3,10,10 | 0,3,10,10,BODY | 0,0,10,10 | 10,10 | 10px 10px 0px auto
  c: 10,3,12,10 | 10,3,12,10,BODY | 0,0,12,10 | 12,10 | 12px 10px 0px auto
  d: 10,3,12,10 | 10,3,12,10,BODY | 0,0,12,10 | 12,10 | 12px 10px 0px auto
<section id=b style='padding:10px'><h1 id=c style='margin:10px 0;height:20px'></h1><p id=d style='margin:5px 0;height:10px'></p></section>
  b: 0,0,800,75 | 0,0,800,75,BODY | 0,0,800,75 | 800,75 | 780px 55px 0px auto
  c: 10,20,780,20 | 10,20,780,20,BODY | 0,0,780,20 | 780,20 | 780px 20px 0px auto
  d: 10,50,780,10 | 10,50,780,10,BODY | 0,0,780,10 | 780,10 | 780px 10px 0px auto
<div id=b style='transform:translate(10px,20px);width:10px;height:10px'></div>
  b: 10,20,10,10 | 0,0,10,10,BODY | 0,0,10,10 | 10,10 | 10px 10px 0px auto
<div id=b style='height:30px'>x</div><div id=c style='position:absolute;height:5px;width:6px'></div><div id=d style='margin-top:3px;height:4px'></div>
  b: 0,0,800,30 | 0,0,800,30,BODY | 0,0,800,30 | 800,30 | 800px 30px 0px auto
  c: 0,30,6,5 | 0,30,6,5,BODY | 0,0,6,5 | 6,5 | 6px 5px 0px 0px
  d: 0,33,800,4 | 0,33,800,4,BODY | 0,0,800,4 | 800,4 | 800px 4px 0px auto
<div id=b style='width:300px'><div id=c style='float:left;width:50px;height:30px;margin:2px'></div><div id=d style='height:10px'></div><div id=e style='overflow:hidden;height:5px'></div></div>
  b: 0,0,300,15 | 0,0,300,15,BODY | 0,0,300,15 | 300,32 | 300px 15px 0px auto
  c: 2,2,50,30 | 2,2,50,30,BODY | 0,0,50,30 | 50,30 | 50px 30px 2px auto
  d: 0,0,300,10 | 0,0,300,10,BODY | 0,0,300,10 | 300,10 | 300px 10px 0px auto
  e: 54,10,246,5 | 54,10,246,5,BODY | 0,0,246,5 | 246,5 | 246px 5px 0px auto
<div id=b style='width:300px;overflow:hidden'><div id=c style='float:left;width:200px;height:30px'></div><div id=d style='float:left;width:200px;height:10px'></div><div id=e style='float:right;width:50px;height:5px'></div></div>
  b: 0,0,300,40 | 0,0,300,40,BODY | 0,0,300,40 | 300,40 | 300px 40px 0px auto
  c: 0,0,200,30 | 0,0,200,30,BODY | 0,0,200,30 | 200,30 | 200px 30px 0px auto
  d: 0,30,200,10 | 0,30,200,10,BODY | 0,0,200,10 | 200,10 | 200px 10px 0px auto
  e: 250,30,50,5 | 250,30,50,5,BODY | 0,0,50,5 | 50,5 | 50px 5px 0px auto
<div id=b style='width:300px'><div id=c style='float:left;width:50px;height:30px'></div><div id=d style='float:left;clear:left;width:40px;height:10px'></div><div id=e style='clear:left;height:5px'></div></div>
  b: 0,0,300,45 | 0,0,300,45,BODY | 0,0,300,45 | 300,45 | 300px 45px 0px auto
  c: 0,0,50,30 | 0,0,50,30,BODY | 0,0,50,30 | 50,30 | 50px 30px 0px auto
  d: 0,30,40,10 | 0,30,40,10,BODY | 0,0,40,10 | 40,10 | 40px 10px 0px auto
  e: 0,40,300,5 | 0,40,300,5,BODY | 0,0,300,5 | 300,5 | 300px 5px 0px auto
<table id=b style='width:200px'><tr id=c><td id=d style='width:50px;height:20px'></td><td id=e></td></tr></table>
  b: 0,0,200,26 | 0,0,200,26,BODY | 0,0,200,26 | 200,26 | 200px 26px 0px auto
  c: 2,2,196,22 | 2,2,196,22,b | 0,0,196,22 | 196,22 | 196px 22px 0px auto
  d: 2,2,52,22 | 2,2,52,22,b | 0,0,52,22 | 52,22 | 50px 20px 0px auto
  e: 56,2,142,22 | 56,2,142,22,b | 0,0,142,22 | 142,22 | 140px 20px 0px auto
<div id=b style='display:grid;grid-template-columns:50px 60px;grid-auto-rows:20px;width:300px;justify-content:center'><div id=c style='grid-column:2'></div><div id=d style='grid-column:1 / 3'></div><div id=e style='grid-row:3;grid-column:1'></div></div>
  b: 0,0,300,60 | 0,0,300,60,BODY | 0,0,300,60 | 300,60 | 300px 60px 0px auto
  c: 145,0,60,20 | 145,0,60,20,BODY | 0,0,60,20 | 60,20 | 60px 20px 0px auto
  d: 95,20,110,20 | 95,20,110,20,BODY | 0,0,110,20 | 110,20 | 110px 20px 0px auto
  e: 95,40,50,20 | 95,40,50,20,BODY | 0,0,50,20 | 50,20 | 50px 20px 0px auto
<div id=b style='display:grid;grid-template-areas:"a a" "b c";width:200px;height:100px;gap:4px'><div id=c style='grid-area:a'></div><div id=d style='grid-area:b'></div><div id=e style='grid-area:c;align-self:center;height:10px'></div></div>
  b: 0,0,200,100 | 0,0,200,100,BODY | 0,0,200,100 | 200,100 | 200px 100px 0px auto
  c: 0,0,200,43 | 0,0,200,43,BODY | 0,0,200,43 | 200,43 | 200px 43px 0px auto
  d: 0,47,98,53 | 0,47,98,53,BODY | 0,0,98,53 | 98,53 | 98px 53px 0px auto
  e: 102,68.5,98,10 | 102,69,98,10,BODY | 0,0,98,10 | 98,10 | 98px 10px 0px auto
<div id=b style='display:grid;place-items:center;width:200px;height:100px'><div id=c style='width:20px;height:10px'></div></div>
  b: 0,0,200,100 | 0,0,200,100,BODY | 0,0,200,100 | 200,100 | 200px 100px 0px auto
  c: 90,45,20,10 | 90,45,20,10,BODY | 0,0,20,10 | 20,10 | 20px 10px 0px auto
<div id=b style='display:grid;grid-template-columns:repeat(auto-fill,minmax(80px,1fr));width:300px'><div id=c style='height:3px'></div><div id=d></div><div id=e></div></div>
  b: 0,0,300,3 | 0,0,300,3,BODY | 0,0,300,3 | 300,3 | 300px 3px 0px auto
  c: 0,0,100,3 | 0,0,100,3,BODY | 0,0,100,3 | 100,3 | 100px 3px 0px auto
  d: 100,0,100,3 | 100,0,100,3,BODY | 0,0,100,3 | 100,3 | 100px 3px 0px auto
  e: 200,0,100,3 | 200,0,100,3,BODY | 0,0,100,3 | 100,3 | 100px 3px 0px auto
<div id=b style='display:flex;width:300px;height:60px'><div id=c style='width:50px;display:flex;flex-direction:column'><div id=d style='flex:1'></div><div id=e style='height:10px'></div></div></div>
  b: 0,0,300,60 | 0,0,300,60,BODY | 0,0,300,60 | 300,60 | 300px 60px 0px auto
  c: 0,0,50,60 | 0,0,50,60,BODY | 0,0,50,60 | 50,60 | 50px 60px 0px auto
  d: 0,0,50,50 | 0,0,50,50,BODY | 0,0,50,50 | 50,50 | 50px 50px 0px auto
  e: 0,50,50,10 | 0,50,50,10,BODY | 0,0,50,10 | 50,10 | 50px 10px 0px auto
<div id=b style='display:flex;align-items:flex-start;width:300px'><div id=c style='width:50px;margin:auto;height:9px'></div><div id=d style='min-width:80px;flex:0 0 10px;height:12px'></div><div id=e style='flex:1;max-width:30px;height:4px'></div></div>
  b: 0,0,300,12 | 0,0,300,12,BODY | 0,0,300,12 | 300,12 | 300px 12px 0px auto
  c: 70,1.5,50,9 | 70,2,50,9,BODY | 0,0,50,9 | 50,9 | 50px 9px 70px auto
  d: 190,0,80,12 | 190,0,80,12,BODY | 0,0,80,12 | 80,12 | 80px 12px 0px auto
  e: 270,0,30,4 | 270,0,30,4,BODY | 0,0,30,4 | 30,4 | 30px 4px 0px auto
<div id=b style='display:flex;flex-wrap:wrap;width:100px;height:100px;gap:5px'><div id=c style='width:60px;height:10px'></div><div id=d style='width:60px;height:10px'></div></div>
  b: 0,0,100,100 | 0,0,100,100,BODY | 0,0,100,100 | 100,100 | 100px 100px 0px auto
  c: 0,0,60,10 | 0,0,60,10,BODY | 0,0,60,10 | 60,10 | 60px 10px 0px auto
  d: 0,52.5,60,10 | 0,53,60,10,BODY | 0,0,60,10 | 60,10 | 60px 10px 0px auto
<div id=b style='display:inline-flex;gap:3px'><div id=c style='width:20px;height:10px'></div><div id=d style='width:20px;height:10px;order:-1'></div></div>
  b: 0,3,43,10 | 0,3,43,10,BODY | 0,0,43,10 | 43,10 | 43px 10px 0px auto
  c: 23,3,20,10 | 23,3,20,10,BODY | 0,0,20,10 | 20,10 | 20px 10px 0px auto
  d: 0,3,20,10 | 0,3,20,10,BODY | 0,0,20,10 | 20,10 | 20px 10px 0px auto
<div id=b style='width:100px;border:2px solid'><div id=c style='margin-left:-10px;margin-top:-3px;height:10px'></div></div>
  b: 0,0,104,11 | 0,0,104,11,BODY | 2,2,100,7 | 100,7 | 100px 7px 0px auto
  c: -8,-1,110,10 | -8,-1,110,10,BODY | 0,0,110,10 | 110,10 | 110px 10px -10px auto
<div id=b style='min-width:50%;width:10px;height:1px'></div><div id=c style='max-width:50%;height:1px'></div>
  b: 0,0,400,1 | 0,0,400,1,BODY | 0,0,400,1 | 400,1 | 400px 1px 0px auto
  c: 0,1,400,1 | 0,1,400,1,BODY | 0,0,400,1 | 400,1 | 400px 1px 0px auto
<div id=b style='position:relative;width:100px;height:50px'><span id=c style='position:absolute;bottom:0;right:0;width:10px;height:10px;border:1px solid'></span><div id=d style='position:absolute;width:50%;height:50%;left:25%'></div></div>
  b: 0,0,100,50 | 0,0,100,50,BODY | 0,0,100,50 | 100,50 | 100px 50px 0px 0px
  c: 88,38,12,12 | 88,38,12,12,b | 1,1,10,10 | 10,10 | 10px 10px 0px 88px
  d: 25,0,50,25 | 25,0,50,25,b | 0,0,50,25 | 50,25 | 50px 25px 0px 25px
<div id=b style='position:absolute;top:10px;left:10px;border:1px solid'><div id=c style='width:30px;height:10px'></div></div>
  b: 10,10,32,12 | 10,10,32,12,BODY | 1,1,30,10 | 30,10 | 30px 10px 0px 10px
  c: 11,11,30,10 | 0,0,30,10,b | 0,0,30,10 | 30,10 | 30px 10px 0px auto
<div id=b style='padding:5px'><div id=c style='position:absolute;height:5px;width:6px'></div></div>
  b: 0,0,800,10 | 0,0,800,10,BODY | 0,0,800,10 | 800,10 | 790px 0px 0px auto
  c: 5,5,6,5 | 5,5,6,5,BODY | 0,0,6,5 | 6,5 | 6px 5px 0px 5px
<fieldset id=b style='height:10px'></fieldset><hr id=c><blockquote id=d style='height:3px'></blockquote>
  b: 2,0,796,29.59375 | 2,0,796,30,BODY | 2,2,792,26 | 792,26 | 768px 10px 2px auto
  c: 0,37.59375,800,2 | 0,38,800,2,BODY | 1,1,798,0 | 798,0 | 798px 0px 0px auto
  d: 40,55.59375,720,3 | 40,56,720,3,BODY | 0,0,720,3 | 720,3 | 720px 3px 40px auto
<h1 id=b style='height:3px'></h1><h3 id=c style='height:3px'></h3><dl id=d><dd id=e style='height:3px'></dd></dl>
  b: 0,21.4375,800,3 | 0,21,800,3,BODY | 0,0,800,3 | 800,3 | 800px 3px 0px auto
  c: 0,45.875,800,3 | 0,46,800,3,BODY | 0,0,800,3 | 800,3 | 800px 3px 0px auto
  d: 0,67.59375,800,3 | 0,68,800,3,BODY | 0,0,800,3 | 800,3 | 800px 3px 0px auto
  e: 40,67.59375,760,3 | 40,68,760,3,BODY | 0,0,760,3 | 760,3 | 760px 3px 40px auto
<div id=b style='font-size:20px;height:1em;width:2em;margin-left:1rem'><div id=c style='font-size:50%;width:3em;height:1em'></div></div>
  b: 16,0,40,20 | 16,0,40,20,BODY | 0,0,40,20 | 40,20 | 40px 20px 16px auto
  c: 16,0,30,10 | 16,0,30,10,BODY | 0,0,30,10 | 30,10 | 30px 10px 0px auto
<div id=b style='border-width:1px 2px 3px 4px;border-style:solid;width:40px;height:30px'></div>
  b: 0,0,46,34 | 0,0,46,34,BODY | 4,1,40,30 | 40,30 | 40px 30px 0px auto
<div id=b style='width:100px;margin:10px'><img id=c width=30 height=20 style='display:block'><img id=d style='width:50%;height:10px;display:block'></div>
  b: 10,10,100,30 | 10,10,100,30,BODY | 0,0,100,30 | 100,30 | 100px 30px 10px auto
  c: 10,10,30,20 | 10,10,30,20,BODY | 0,0,30,20 | 30,20 | 30px 20px 0px auto
  d: 10,30,50,10 | 10,30,50,10,BODY | 0,0,50,10 | 50,10 | 50px 10px 0px auto
[b.scrollTop, b.scrollLeft, b.scrollHeight, b.scrollWidth, b.clientHeight].join() => 0,0,336,200,50
b.scrollTop = 30; [b.scrollTop, i.getBoundingClientRect().top - b.getBoundingClientRect().top, i.offsetTop].join() => 30,73,100
b.scrollTop = 9999; b.scrollTop => 286
b.scrollTop = -5; b.scrollTop => 0
b.scrollTo(0, 20); b.scrollTop => 20
b.scrollTo({ top: 25 }); b.scrollBy(0, 5); b.scrollBy({ top: -10 }); b.scrollTop => 20
p.scrollTop = 5; p.scrollTop => 0
i.scrollIntoView(); b.scrollTop => 100
b.scrollTop = 0; i.scrollIntoView({ block: 'end' }); b.scrollTop => 70
b.scrollTop = 0; i.scrollIntoView({ block: 'center' }); b.scrollTop => 85
b.scrollTop = 0; i.scrollIntoView({ block: 'nearest' }); b.scrollTop => 70
b.scrollTop = 0; i.scrollIntoView(false); b.scrollTop => 70
i.checkVisibility() + '' + n.checkVisibility() + v.checkVisibility() + v.checkVisibility({ visibilityProperty: true }) + v.checkVisibility({ checkOpacity: true }) => truefalsetruefalsefalse
n.getClientRects().length + ' ' + i.getClientRects().length + ' ' + i.getClientRects()[0].width + ' ' + i.getClientRects().item(0).width + i.getClientRects().item(3) => 0 1 30 30null
JSON.stringify(n.getBoundingClientRect()) => {"x":0,"y":0,"width":0,"height":0,"top":0,"right":0,"bottom":0,"left":0}
n.offsetParent + '|' + n.offsetWidth + '|' + String(document.body.offsetParent) + '|' + i.offsetParent.id + '|' + f.offsetParent => null|0|null|b|null
document.elementFromPoint(5, 5).id + '|' + document.elementsFromPoint(5, 5).map(e => e.id || e.tagName).join() => p|p,b,BODY,HTML
document.elementFromPoint(-1, 5) + '|' + document.elementsFromPoint(-1, 5).length => null|0
document.elementFromPoint(305, 3).id + '|' + document.elementFromPoint(700, 700).tagName => f|HTML
document.elementFromPoint() => TypeError: Failed to execute 'elementFromPoint' on 'Document': 2 arguments required, but only 0 present.
b.getHTML().length === b.innerHTML.length => true
p.outerText = 'a\nb'; b.innerHTML.slice(0, 20) => a<br>b<div id="i" st
b.setPointerCapture(1) => undefined
b.hasPointerCapture(1) => false
b.prefix + '|' + b.currentCSSZoom => null|1
[document.documentElement.clientWidth === innerWidth, document.documentElement.scrollTop, document.documentElement.scrollHeight >= innerHeight].join() => true,0,true
b.style.transform = 'scale(2)'; const r = b.getBoundingClientRect(); b.style.transform = ''; [r.width, r.height, r.x, r.y].join() => 412,112,-103,-28
b.style.transform = 'rotate(90deg)'; const r = b.getBoundingClientRect(); b.style.transform = ''; [r.width, r.height, r.x, r.y].map(Math.round).join() => 56,206,75,-75
'offsetWidth' in b && 'scrollTop' in b && 'getClientRects' in b => true
[b.clientLeft, b.clientTop, f.clientLeft].join() => 3,3,1
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_boxes.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS boxes of a page')


if __name__ == '__main__':
    main()
