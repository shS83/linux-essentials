#include "golden_torus_scene.h"

#include <QFile>
#include <QVector2D>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace {
constexpr float pi=std::numbers::pi_v<float>, tau=2*pi;
constexpr float outerMajor=1.92f, outerTube=.11f, floorY=-3.18f;
struct Vertex { float x,y,z,nx,ny,nz,phase,angle; };
QString shaderPath(const char *name) {
    return QStringLiteral(":/shaders/")+QString::fromLatin1(name);
}
QString shaderSource(const char *name) {
    QFile file(shaderPath(name));
    if(!file.open(QIODevice::ReadOnly))return {};
    return QString::fromUtf8(file.readAll());
}
}

void GoldenTorusScene::setSpectrum(const QVector<float> &fft,int sampleRate) {
    target_.fill(0);
    if(fft.isEmpty() || sampleRate<=0)return;
    const float high=std::min(20000.f,sampleRate*.5f);
    const float range=std::log(high/30.f);
    if(range<=0)return;
    for(int i=1;i<fft.size();++i){
        float frequency=float(i)*sampleRate/(2.f*fft.size());
        if(frequency<30 || frequency>=high)continue;
        int band=std::clamp(int(std::log(frequency/30.f)/range*bands),0,bands-1);
        target_[band]=std::max(target_[band],std::clamp(fft[i],0.f,1.f));
    }
    for(float &value:target_)value=std::pow(std::clamp((value-.025f)*1.45f,0.f,1.f),.72f);
    spectrumAge_.start();
}

void GoldenTorusScene::reset() {
    target_.fill(0);motion_.fill(0);profile_.fill(0);
    elapsed_=pulse_=0;spectrumAge_.invalidate();
}

bool GoldenTorusScene::makeMesh(Mesh &mesh,float major,float tube,int rings,int sides) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    vertices.reserve(size_t(rings+1)*(sides+1));
    indices.reserve(size_t(rings)*sides*6);
    for(int i=0;i<=rings;++i){
        float u=tau*i/rings,cu=std::cos(u),su=std::sin(u);
        for(int j=0;j<=sides;++j){
            float v=tau*j/sides,cv=std::cos(v),sv=std::sin(v),rho=major+tube*cv;
            vertices.push_back({rho*cu,tube*sv,rho*su,cv*cu,sv,cv*su,float(i)/rings,v});
        }
    }
    for(int i=0;i<rings;++i)for(int j=0;j<sides;++j){
        uint32_t a=uint32_t(i*(sides+1)+j),b=a+uint32_t(sides+1),c=a+1,d=b+1;
        indices.insert(indices.end(),{a,c,b,b,c,d});
    }
    glGenVertexArrays(1,&mesh.vao);glBindVertexArray(mesh.vao);
    glGenBuffers(1,&mesh.vbo);glBindBuffer(GL_ARRAY_BUFFER,mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(vertices.size()*sizeof(Vertex)),vertices.data(),GL_STATIC_DRAW);
    glGenBuffers(1,&mesh.ibo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(indices.size()*sizeof(uint32_t)),indices.data(),GL_STATIC_DRAW);
    for(int attribute=0;attribute<3;++attribute){
        int location=program_->attributeLocation(attribute==0?"in_position":attribute==1?"in_normal":"in_params");
        if(location<0)return false;
        glEnableVertexAttribArray(GLuint(location));
        glVertexAttribPointer(GLuint(location),attribute<2?3:2,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                              reinterpret_cast<void*>(uintptr_t((attribute==0?0:attribute==1?3:6)*sizeof(float))));
    }
    mesh.indices=GLsizei(indices.size());glBindVertexArray(0);return true;
}

bool GoldenTorusScene::makeFloor() {
    constexpr float spread=70;
    const std::array<Vertex,4> vertices{{
        {-spread,floorY,-spread,0,1,0,0,0},{spread,floorY,-spread,0,1,0,0,0},
        {spread,floorY,spread,0,1,0,0,0},{-spread,floorY,spread,0,1,0,0,0}}};
    const std::array<uint32_t,6> indices{{0,2,1,0,3,2}};
    glGenVertexArrays(1,&floor_.vao);glBindVertexArray(floor_.vao);
    glGenBuffers(1,&floor_.vbo);glBindBuffer(GL_ARRAY_BUFFER,floor_.vbo);
    glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices.data(),GL_STATIC_DRAW);
    glGenBuffers(1,&floor_.ibo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,floor_.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),indices.data(),GL_STATIC_DRAW);
    for(int attribute=0;attribute<3;++attribute){
        int location=program_->attributeLocation(attribute==0?"in_position":attribute==1?"in_normal":"in_params");
        if(location<0)return false;
        glEnableVertexAttribArray(GLuint(location));
        glVertexAttribPointer(GLuint(location),attribute<2?3:2,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                              reinterpret_cast<void*>(uintptr_t((attribute==0?0:attribute==1?3:6)*sizeof(float))));
    }
    floor_.indices=6;glBindVertexArray(0);return true;
}

bool GoldenTorusScene::initialize() {
    if(ready_)return true;
    if(failed_)return false;
    initializeOpenGLFunctions();
    QString vertex=shaderSource("golden_torus.vert"),fragment=shaderSource("golden_torus.frag");
    if(vertex.isEmpty() || fragment.isEmpty())error_="Golden Torus shader files are missing";
    else{
        program_=std::make_unique<QOpenGLShaderProgram>();
        if(!program_->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex) ||
           !program_->addShaderFromSourceCode(QOpenGLShader::Fragment,fragment) || !program_->link())
            error_=program_->log();
    }
    if(!error_.isEmpty()){failed_=true;release();return false;}
    if(!makeMesh(inner_,1.07f,.53f,144,64) ||
       !makeMesh(outer_,outerMajor,outerTube,2304,32) || !makeFloor()){
        error_="Golden Torus mesh initialization failed";failed_=true;release();return false;
    }
    glGenTextures(1,&spectrumTexture_);glBindTexture(GL_TEXTURE_2D,spectrumTexture_);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R32F,samples,1,0,GL_RED,GL_FLOAT,profile_.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D,0);
    program_->bind();
    program_->setUniformValue("u_spectrum",0);
    program_->setUniformValue("u_inner_scale",.90f);
    program_->setUniformValue("u_outer_major",outerMajor);
    program_->setUniformValue("u_outer_tube",outerTube);
    program_->setUniformValue("u_displace",.78f);
    program_->setUniformValue("u_rainbow_speed",.055f);
    program_->release();
    ready_=true;return true;
}

void GoldenTorusScene::updateProfile(float dt) {
    bool fresh=spectrumAge_.isValid() && spectrumAge_.elapsed()<=280;
    for(int i=0;i<bands;++i){
        float wanted=fresh?target_[i]:0;
        float rate=wanted>motion_[i]?32.f:8.5f;
        motion_[i]+=(wanted-motion_[i])*(1-std::exp(-rate*dt));
    }
    for(int i=0;i<samples;++i){
        float phase=(i+.5f)*teeth/samples;
        int tooth=int(phase);
        float bandPosition=(tooth+.5f)/3.f-.5f;
        int left=int(std::floor(bandPosition));
        float mix=bandPosition-left;
        int a=(left+bands)%bands,b=(left+1+bands)%bands;
        float height=motion_[a]*(1-mix)+motion_[b]*mix;
        float distance=std::abs(phase-tooth-.5f)*2.f;
        profile_[i]=height*std::pow(std::max(1.f-distance/.90f,0.f),1.10f);
    }
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,spectrumTexture_);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,samples,1,GL_RED,GL_FLOAT,profile_.data());
}

void GoldenTorusScene::draw(const Mesh &mesh,int object,int mirror) {
    program_->setUniformValue("u_object",object);
    program_->setUniformValue("u_mirror",mirror);
    glBindVertexArray(mesh.vao);
    glDrawElements(GL_TRIANGLES,mesh.indices,GL_UNSIGNED_INT,nullptr);
}

bool GoldenTorusScene::paint(float dt,int width,int height,GLuint target,float beat) {
    if(width<=0 || height<=0 || !initialize())return false;
    dt=std::clamp(dt,0.f,.10f);elapsed_+=dt;
    float wanted=std::clamp(beat,0.f,1.f);
    pulse_+=(wanted-pulse_)*(1-std::exp(-(wanted>pulse_?23.f:5.2f)*dt));
    updateProfile(dt);
    glBindFramebuffer(GL_FRAMEBUFFER,target);glViewport(0,0,width,height);
    glClearColor(.012f,.014f,.029f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);
    program_->bind();
    program_->setUniformValue("u_time",elapsed_);
    program_->setUniformValue("u_aspect",float(width)/height);
    program_->setUniformValue("u_pulse",.14f*pulse_);
    draw(inner_,0,1);draw(outer_,2,1);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    draw(floor_,1,0);glDisable(GL_BLEND);
    draw(inner_,0,0);draw(outer_,2,0);
    glBindVertexArray(0);program_->release();glDisable(GL_DEPTH_TEST);
    return true;
}

void GoldenTorusScene::release() {
    if(inner_.vao || outer_.vao || floor_.vao){
        for(Mesh *mesh:{&inner_,&outer_,&floor_}){
            if(mesh->vao)glDeleteVertexArrays(1,&mesh->vao);
            if(mesh->vbo)glDeleteBuffers(1,&mesh->vbo);
            if(mesh->ibo)glDeleteBuffers(1,&mesh->ibo);
            *mesh={};
        }
    }
    if(spectrumTexture_){glDeleteTextures(1,&spectrumTexture_);spectrumTexture_=0;}
    program_.reset();ready_=false;
}
