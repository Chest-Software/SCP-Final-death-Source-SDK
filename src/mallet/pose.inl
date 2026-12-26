// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Read the first frame of an embedded, non-additive Source sequence.
// Vertex coordinates in the VVD are in bind space. VMF angles apply only after skinning.
static QList<QMatrix4x4> initialPose(const StudioData &m,B sequence){
    int bones=m.count(156,256),anims=m.count(180,65536),seqs=m.count(188,65536);
    if(!bones||!anims||!seqs||(m.i(152)&0x10))return {}; // STUDIOHDR_FLAGS_STATIC_PROP
    qint64 seq=m.i(192);
    if(!sequence.isEmpty())for(int k=0;k<seqs;k++){
        qint64 s=seq+212LL*k;
        if(m.name(s+m.i(s+4))==sequence){seq=s;break;}
    }
    if(!m.i(seq+56)||(m.i(seq+12)&4))return {};
    int idx=m.word(seq+m.i(seq+60));if(idx>=anims)return {};
    qint64 desc=m.i(184)+100LL*idx;
    if(m.i(desc+52)||!m.i(desc+56)||m.i(desc+80)>0||(m.i(desc+12)&4))return {};
    qint64 p=desc+m.i(desc+56);
    QList<qint64> channel(bones,-1);
    bool active=false;
    for(int k=0;k<bones;k++){
        int id=uchar(*m.at(p,4));if(id>=bones)break;
        int flags=uchar(*m.at(p+1,1));if(flags&16)return {};
        if(flags){channel[id]=p;active=true;}
        int next=m.word(p+2);if(!next)break;p+=next;
    }
    if(!active)return {};
    auto unpack=[&](V xyz,bool negative){
        float w=std::sqrt(qMax(0.f,1.f-xyz.lengthSquared()));
        return QQuaternion(negative?-w:w,xyz).normalized();
    };
    auto half=[&](qint64 pos){
        quint16 value=m.word(pos);qfloat16 a;memcpy(&a,&value,2);
        if(!std::isfinite(float(a)))throw 1;return float(a);
    };
    auto frame0=[&](qint64 ptr,int c){
        int offset=m.word(ptr+2*c);
        return offset&&*m.at(ptr+offset,2)?int(qint16(m.word(ptr+offset+2))):0;
    };
    QList<QMatrix4x4> global,skin;
    for(int k=0;k<bones;k++){
        qint64 bone=m.i(160)+216LL*k;
        int parent=m.i(bone+4);if(parent>=k||parent< -1)return {};
        V pos=m.vec3(bone+32);QQuaternion rot(m.f(bone+56),m.vec3(bone+44));
        if(channel[k]>=0){
            p=channel[k]+4;int flags=uchar(*m.at(p-3,1));
            if(flags&32){
                quint64 bits=qFromLittleEndian<quint64>(m.at(p,8));V xyz;
                for(int c=0;c<3;c++)xyz[c]=(int((bits>>(21*c))&0x1fffff)-1048576)/1048576.5f;
                rot=unpack(xyz,bits>>63);
            }else if(flags&2){
                int z=m.word(p+4);
                rot=unpack({(m.word(p)-32768)/32768.f,(m.word(p+2)-32768)/32768.f,((z&0x7fff)-16384)/16384.f},z&0x8000);
            }else if(flags&8){
                V ang=m.vec3(bone+60);
                for(int c=0;c<3;c++)ang[c]+=frame0(p,c)*m.f(bone+84+c*4);
                rot=QQuaternion::fromAxisAndAngle(axis(2),ang.z()/rad)*QQuaternion::fromAxisAndAngle(axis(1),ang.y()/rad)*QQuaternion::fromAxisAndAngle(axis(0),ang.x()/rad);
            }
            if(flags&1){
                qint64 t=p+((flags&32)?8:(flags&2)?6:0);
                pos=V(half(t),half(t+2),half(t+4));
            }else if(flags&4){
                for(int c=0;c<3;c++)pos[c]+=frame0(p+((flags&8)?6:0),c)*m.f(bone+72+c*4);
            }
        }
        QMatrix4x4 local;if(parent>=0)local=global.at(parent);
        local.translate(pos);local.rotate(rot.normalized());global.append(local);
        QMatrix4x4 inv;
        for(int r=0;r<3;r++)for(int col=0;col<4;col++)inv(r,col)=m.f(bone+96+16*r+4*col);
        skin.append(local*inv);
    }
    return skin;
}
