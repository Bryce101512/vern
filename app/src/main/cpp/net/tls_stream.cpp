#include "tls_stream.h"

#include <algorithm>
#include <mutex>

#include "../core/log.h"

namespace vern {
namespace {

constexpr int kConnectMs = 10000;
constexpr int kSilenceMs = 75000;  // a sleeping server needs up to a minute to wake
constexpr int kChunk = 8192;

// Makes the calling thread known to the Java VM for as long as the thread lives.
JNIEnv* envFor(JavaVM* vm) {
    struct Attached {
        JavaVM* vm = nullptr;
        ~Attached() { if (vm) vm->DetachCurrentThread(); }
    };
    static thread_local Attached attached;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) return env;
#ifdef __ANDROID__
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
#else
    if (vm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) != JNI_OK) return nullptr;
#endif
    attached.vm = vm;
    return env;
}

// Frees every Java reference made inside a scope.
struct Frame {
    JNIEnv* env;
    explicit Frame(JNIEnv* e) : env(e) { env->PushLocalFrame(32); }
    ~Frame() { env->PopLocalFrame(nullptr); }
};

bool failed(JNIEnv* env, const char* what) {
    if (!env->ExceptionCheck()) return false;
    jthrowable error = env->ExceptionOccurred();
    env->ExceptionClear();
    const jclass object = env->FindClass("java/lang/Object");
    const auto text = jstring(env->CallObjectMethod(error, env->GetMethodID(object, "toString", "()Ljava/lang/String;")));
    if (env->ExceptionCheck()) env->ExceptionClear();
    const char* chars = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
    VLOGW("Network: %s: %s", what, chars ? chars : "unknown error");
    if (chars) env->ReleaseStringUTFChars(text, chars);
    return true;
}

class TlsStream final : public Stream {
public:
    explicit TlsStream(JavaVM* vm) : vm_(vm) {}
    ~TlsStream() override {
        close();
        if (JNIEnv* env = envFor(vm_))
            for (jobject o : {socket_, tls_, in_, out_, jobject(readBuffer_), jobject(writeBuffer_)})
                if (o) env->DeleteGlobalRef(o);
    }

    bool open(const std::string& host, int port) override {
        JNIEnv* env = envFor(vm_);
        if (!env) return false;
        Frame frame(env);
        const jstring name = env->NewStringUTF(host.c_str());

        // A plain socket first, because only it has a connection timeout.
        const jclass socketClass = env->FindClass("java/net/Socket");
        const jobject plain = env->NewObject(socketClass, env->GetMethodID(socketClass, "<init>", "()V"));
        const jclass addressClass = env->FindClass("java/net/InetSocketAddress");
        const jobject address = env->NewObject(addressClass, env->GetMethodID(addressClass, "<init>", "(Ljava/lang/String;I)V"), name, jint(port));
        if (failed(env, "address")) return false;
        if (!keep(env, plain, &socket_)) return false;
        env->CallVoidMethod(plain, env->GetMethodID(socketClass, "connect", "(Ljava/net/SocketAddress;I)V"), address, jint(kConnectMs));
        if (failed(env, "connect")) return false;
        env->CallVoidMethod(plain, env->GetMethodID(socketClass, "setTcpNoDelay", "(Z)V"), JNI_TRUE);
        env->CallVoidMethod(plain, env->GetMethodID(socketClass, "setSoTimeout", "(I)V"), jint(kSilenceMs));
        if (failed(env, "socket options")) return false;

        const jclass factoryClass = env->FindClass("javax/net/ssl/SSLSocketFactory");
        const jobject factory = env->CallStaticObjectMethod(factoryClass, env->GetStaticMethodID(factoryClass, "getDefault", "()Ljavax/net/SocketFactory;"));
        if (failed(env, "TLS factory")) return false;
        const jobject tls = env->CallObjectMethod(factory, env->GetMethodID(factoryClass, "createSocket", "(Ljava/net/Socket;Ljava/lang/String;IZ)Ljava/net/Socket;"),
                                                  plain, name, jint(port), JNI_TRUE);
        if (failed(env, "TLS socket")) return false;
        if (!keep(env, tls, &tls_)) return false;

        // Without this line Java checks the certificate but not that it belongs to this host.
        const jclass tlsClass = env->FindClass("javax/net/ssl/SSLSocket");
        const jclass paramsClass = env->FindClass("javax/net/ssl/SSLParameters");
        const jobject params = env->CallObjectMethod(tls, env->GetMethodID(tlsClass, "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;"));
        env->CallVoidMethod(params, env->GetMethodID(paramsClass, "setEndpointIdentificationAlgorithm", "(Ljava/lang/String;)V"), env->NewStringUTF("HTTPS"));
        env->CallVoidMethod(tls, env->GetMethodID(tlsClass, "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V"), params);
        if (failed(env, "TLS settings")) return false;
        env->CallVoidMethod(tls, env->GetMethodID(tlsClass, "startHandshake", "()V"));
        if (failed(env, "TLS handshake")) return false;

        in_ = env->NewGlobalRef(env->CallObjectMethod(tls, env->GetMethodID(socketClass, "getInputStream", "()Ljava/io/InputStream;")));
        out_ = env->NewGlobalRef(env->CallObjectMethod(tls, env->GetMethodID(socketClass, "getOutputStream", "()Ljava/io/OutputStream;")));
        if (failed(env, "streams")) return false;
        readBuffer_ = jbyteArray(env->NewGlobalRef(env->NewByteArray(kChunk)));
        writeBuffer_ = jbyteArray(env->NewGlobalRef(env->NewByteArray(kChunk)));
        readMethod_ = env->GetMethodID(env->FindClass("java/io/InputStream"), "read", "([BII)I");
        writeMethod_ = env->GetMethodID(env->FindClass("java/io/OutputStream"), "write", "([BII)V");
        return !failed(env, "buffers");
    }

    int read(uint8_t* data, int size) override {
        JNIEnv* env = envFor(vm_);
        if (!env || !in_) return 0;
        Frame frame(env);
        const jint n = env->CallIntMethod(in_, readMethod_, readBuffer_, 0, std::min(size, kChunk));
        if (failed(env, "read") || n <= 0) return 0;
        env->GetByteArrayRegion(readBuffer_, 0, n, reinterpret_cast<jbyte*>(data));
        return n;
    }

    bool write(const uint8_t* data, size_t size) override {
        JNIEnv* env = envFor(vm_);
        if (!env || !out_) return false;
        Frame frame(env);
        while (size > 0) {
            const jint n = jint(std::min(size, size_t(kChunk)));
            env->SetByteArrayRegion(writeBuffer_, 0, n, reinterpret_cast<const jbyte*>(data));
            env->CallVoidMethod(out_, writeMethod_, writeBuffer_, 0, n);
            if (failed(env, "write")) return false;
            data += n;
            size -= size_t(n);
        }
        return true;
    }

    void close() override {
        jobject socket;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) return;
            closed_ = true;
            socket = socket_;
        }
        JNIEnv* env = socket ? envFor(vm_) : nullptr;
        if (!env) return;
        Frame frame(env);
        // Closing the plain socket underneath never waits for the other side.
        env->CallVoidMethod(socket, env->GetMethodID(env->FindClass("java/net/Socket"), "close", "()V"));
        failed(env, "close");
    }

private:
    // Remembers a socket so close() can reach it. False if close() already happened.
    bool keep(JNIEnv* env, jobject object, jobject* slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        *slot = env->NewGlobalRef(object);
        return !closed_;
    }

    JavaVM* vm_;
    std::mutex mutex_;
    bool closed_ = false;
    jobject socket_ = nullptr, tls_ = nullptr, in_ = nullptr, out_ = nullptr;
    jbyteArray readBuffer_ = nullptr, writeBuffer_ = nullptr;
    jmethodID readMethod_ = nullptr, writeMethod_ = nullptr;
};

}  // namespace

std::unique_ptr<Stream> makeTlsStream(JavaVM* vm) { return std::make_unique<TlsStream>(vm); }

}  // namespace vern
