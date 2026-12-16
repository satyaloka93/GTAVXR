// Runs inside stereo_batch_test after the normal two-eye reference was validated.
{
    auto cameras=[](unsigned site,double distance){
        const auto& b=gx_board::sites[site];
        const double a=b.yaw*3.141592653589793/180.,c=std::cos(a),s=std::sin(a);
        GxViews v{};
        for(int i=0;i<2;++i){
            const double dx=i?.03125:-.03125;
            auto* m=v.camera[i];
            m[0]=c;m[1]=s;m[6]=1;m[8]=s;m[9]=-c;
            m[12]=b.x+distance*s+dx*c;m[13]=b.y-distance*c+dx*s;m[14]=b.z;m[15]=1;
            auto* p=v.projection[i];
            p[0]=p[5]=1;p[10]=.00001;p[11]=-1;p[14]=.1;
        }
        return v;
    };
    gx_board::Frame projected;
    for(unsigned i=0;i<4;++i){
        demand(gx_board::project(projected,cameras(i,2),i) && projected.closeView,"visible board");
        demand(!gx_board::project(projected,cameras(i,-2),i),"back of board");
        demand(!gx_board::project(projected,cameras(i,12),i),"distant board");
        demand(!gx_board::project(projected,cameras(i,2),(i+1)%4),"cross site");
    }
    gx_board::Tracker test;
    GxFrame frame{};frame.id=21;frame.generation=1234;
    const auto v=cameras(0,2);
    test.report(1,1000);test.record(frame,v,1000);
    demand(test.read(21,1234,1001,projected) && !test.read(22,1234,1001,projected) &&
           !test.read(21,1233,1001,projected) && !test.read(21,1234,1750,projected),"stale board");
    const auto grab=[&](unsigned index){
        std::vector<unsigned> buf(x.width*x.height);
        x.context->CopyResource(readback.Get(),eyes[index].Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        demand(SUCCEEDED(x.context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map)),"board map");
        for(unsigned j=0;j<x.height;++j)
            memcpy(buf.data()+j*x.width,static_cast<uint8_t*>(map.pData)+j*map.RowPitch,x.width*4);
        x.context->Unmap(readback.Get(),0);
        return buf;
    };
    for(bool batched:{false,true}){
        std::vector<unsigned> original;
        for(bool enabled:{false,true}){
            begin(batched);
            GxFrame f{};f.id=x.frame;f.generation=x.generation;
            gx_board::tracker.report(enabled?1:0,GetTickCount64());
            gx_board::tracker.record(f,v,GetTickCount64());
            for(unsigned i=0;i<2;++i){
                std::fill(depths.begin(),depths.end(),.04999f);
                // Right-eye foreground at centre, left-only foreground further left.
                for(unsigned y=0;y<rw;++y){
                    unsigned start=i?rw*48/100:rw*37/100;
                    std::fill_n(depths.begin()+y*rw+start,rw/24,.10f);
                }
                x.context->UpdateSubresource(z.Get(),0,nullptr,depths.data(),4*rw,0);
                eye(i);
            }
            demand(!x.boardFailed && released==2 && finals==2,"board submission");
            const auto right=grab(1);
            if(!enabled){original=right;continue;}
            const auto left=grab(0);
            unsigned verified=0,protectedPixels=0;
            for(unsigned y=0;y<x.height;y+=3)for(unsigned i=0;i<x.width;i+=3){
                const auto j=y*x.width+i;
                const double u=(i+.5)/x.width,t=(y+.5)/x.height;
                const bool blocked=(u>.49 && u<.51) || (u>.37 && u<.38);
                if(u<.21 || u>.77 || t<.30 || t>.70 || blocked){
                    demand(right[j]==original[j],"outside or foreground changed");++protectedPixels;
                }else if(u>.56 && u<.73 && t>.34 && t<.66){
                    // 6.25 cm IPD at two metres gives width/64 pixels of parallax.
                    const auto expected=left[j+x.width/64];
                    for(unsigned shift:{0,8,16})
                        demand(std::abs(int((right[j]>>shift)&255)-int((expected>>shift)&255))<=1,"stereo board alignment");
                    ++verified;
                }
            }
            demand(verified>100 && protectedPixels>1000 && right!=original,"empty board");
            printf("PASS board batched=%d disparity=%u aligned=%u protected=%u\n",batched,x.width/64,verified,protectedPixels);
        }
    }
    gx_board::tracker.report(0,0);
    std::fill(depths.begin(),depths.end(),.2f);
    x.context->UpdateSubresource(z.Get(),0,nullptr,depths.data(),4*rw,0);
    demand(pair(true)==reference,"after board");
}
