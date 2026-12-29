/* Included inside the existing Virtual Dash branch after fresh/ext checks.
 * Existing controls overlay follows this block. All coordinates 800x480. */
{
 char v[64];
 const bool awd_fresh=usb_can.pid&&usb_can.hud&&usb_can.last_awd&&now>=usb_can.last_awd&&now-usb_can.last_awd<1500;
 int mode=awd_fresh?usb_can.awd_mode:-1;
 int ratio=awd_fresh?usb_can.awd_ratio:-1;
 int warning=awd_fresh?usb_can.awd_warning:-1;
 const char *modes[]={"AUTO","SPORT","SNOW","LOCK"};
 char mode_text[20];
 snprintf(mode_text,sizeof mode_text,"%s%s",mode>=0&&mode<4?modes[mode]:"AWD --",warning>0?" !":"");
 const char *mode_label=mode_text;
 const uint32_t warn=warning>0?0xffffb35e:cyan;
 if(!controls) label_centered(650,5,138,32,mode_label,3,warn);
 if(fresh&&usb_can.dash_speed>=0)snprintf(v,sizeof v,"%d",usb_can.dash_speed);else strcpy(v,"---");
 label_centered(236,65,328,132,v,11,white);
 label_centered(503,62,70,25,"km/h",2,sub);
 if(fresh&&usb_can.dash_ect!=-999)snprintf(v,sizeof v,"%d C",usb_can.dash_ect);else strcpy(v,"-- C");
 label_centered(24,94,164,39,v,4,white);
 int temp=fresh&&usb_can.dash_ect!=-999?std::max(0,std::min(100,(usb_can.dash_ect-40)*100/80)):-1;
 cluster_gauge(30,temp,true);label(30,150,"C",2,sub);dash_right(192,150,"H",2,sub);
 label_centered(24,184,164,25,"GEAR",2,sub);
 if(ext&&usb_can.dash_gear>0&&usb_can.dash_gear<=6){if(usb_can.dash_gear==6)strcpy(v,"R");else snprintf(v,sizeof v,"%d",usb_can.dash_gear);}else strcpy(v,"-");
 label_centered(14,211,190,59,v,6,white);
 if(ext&&usb_can.dash_rpm>=0)snprintf(v,sizeof v,"%d",usb_can.dash_rpm);else strcpy(v,"----");
 label_centered(8,277,200,69,v,6,white);
 label_centered(24,347,164,25,"RPM",2,sub);
 if(fresh&&usb_can.dash_up)dash_triangle(239,93,22,18,true,green);
 if(fresh&&usb_can.dash_down)dash_triangle(239,118,22,18,false,green);
 if(fresh&&usb_can.dash_avg>=0)snprintf(v,sizeof v,"%d.%d",usb_can.dash_avg/10,usb_can.dash_avg%10);else strcpy(v,"--.-");
 label_centered(217,220,178,66,v,6,white);
 if(fresh&&usb_can.dash_range>=0)snprintf(v,sizeof v,"%d",usb_can.dash_range);else strcpy(v,"--");
 label_centered(405,220,178,66,v,6,white);
 rect(400,227,1,78,0xff376489);
 label_centered(217,287,178,23,"L/100km",2,sub);
 label_centered(405,287,178,23,"km",2,sub);
 constexpr int bx=230,bw=340,by=329,bh=22;
 rect(bx,by,bw,1,0xff548fb4);rect(bx,by+bh,bw,1,0xff548fb4);rect(bx,by,1,bh,0xff548fb4);rect(bx+bw,by,1,bh+1,0xff548fb4);
 if(fresh&&usb_can.dash_inst>=0)cluster_bar(bx+1,by+2,(bw-2)*std::min(usb_can.dash_inst,300)/300,bh-3);
 for(int i=0;i<=6;i++){int x=bx+bw*i/6;rect(x,by+bh,1,i%2?7:13,sub);if(!(i%2)){snprintf(v,sizeof v,"%d",i*5);label_centered(x-19,365,38,21,v,2,sub);}}
 if(fresh&&usb_can.dash_avg>=0){int x=bx+bw*std::min(usb_can.dash_avg,300)/300;rect(x,by-5,1,5,white);dash_triangle(x-8,by-17,16,11,false,white);}
 if(fresh&&usb_can.dash_fuel>=0)snprintf(v,sizeof v,"%d%%",usb_can.dash_fuel);else strcpy(v,"--%");
 label_centered(610,94,164,39,v,4,white);cluster_gauge(608,fresh?usb_can.dash_fuel:-1,false);
 label(608,150,"E",2,sub);dash_right(770,150,"F",2,sub);
 label_centered(636,149,105,20,controls?mode_label:"ALLGRIP",1,warn);
 // Amber dot means measured coupling input current is nonzero, not measured torque.
 if(awd_fresh&&usb_can.awd_current>0&&warning==0)rect(738,155,5,5,0xffffb35e);
 // Quantized display intensity only; actual normalized control remains 0..255.
 int level=ratio<0||warning!=0?0:(ratio*8+127)/255;
 if(ratio>0&&warning==0&&level==0)level=1;
 awd_picture(level);
 // Four existing wheel-side bars always show estimated complementary axle shares.
 draw_torque_bars(usb_can.rear_torque_percent,rect);
}

