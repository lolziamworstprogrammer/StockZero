// Optional Leela ONNX loader and inference smoke-test.
// This module deliberately does not encode chess positions yet: the exact
// network input format must be verified from the ONNX model metadata first.
#ifdef USE_LEELA
namespace LeelaDNN {
    static cv::dnn::Net net;
    static bool loaded = false;
    static std::string loadedPath;
    static std::string lastError;
    static std::mutex mutex;
#ifdef EMBED_LEELA
    static std::string OptLeelaFile = "<embedded>";
#else
    static std::string OptLeelaFile = "model.onnx";
#endif
    static bool OptUseLeela = false;

    static bool read_model_bytes(const std::string& path, std::vector<unsigned char>& bytes) {
        bytes.clear();
#ifdef EMBED_LEELA
        if (path == "<embedded>") {
            if (!leela_blob_size) { lastError = "embedded Leela model is empty"; return false; }
            bytes.assign(leela_blob, leela_blob + (size_t)leela_blob_size);
            return true;
        }
#endif
        const bool gzip = path.size() >= 3 && path.substr(path.size() - 3) == ".gz";
        if (gzip) {
            gzFile file = gzopen(path.c_str(), "rb");
            if (!file) { lastError = "cannot open gzip model: " + path; return false; }
            unsigned char chunk[1 << 16];
            int count = 0;
            while ((count = gzread(file, chunk, sizeof(chunk))) > 0) {
                if (bytes.size() + (size_t)count > (size_t)1024 * 1024 * 1024) {
                    gzclose(file); bytes.clear();
                    lastError = "decompressed model exceeds 1 GiB safety limit";
                    return false;
                }
                bytes.insert(bytes.end(), chunk, chunk + count);
            }
            int zerr = Z_OK;
            gzerror(file, &zerr);
            gzclose(file);
            if (count < 0 || zerr != Z_OK && zerr != Z_STREAM_END) {
                bytes.clear(); lastError = "gzip decompression failed"; return false;
            }
        } else {
            std::ifstream in(path, std::ios::binary);
            if (!in) { lastError = "cannot open ONNX model: " + path; return false; }
            in.seekg(0, std::ios::end);
            std::streamoff size = in.tellg();
            if (size <= 0 || size > (std::streamoff)1024 * 1024 * 1024) {
                lastError = "invalid ONNX model size"; return false;
            }
            in.seekg(0, std::ios::beg);
            bytes.resize((size_t)size);
            if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
                bytes.clear(); lastError = "failed reading ONNX model"; return false;
            }
        }
        if (bytes.empty()) { lastError = "model file is empty"; return false; }
        return true;
    }

    static bool load(const std::string& path) {
        std::lock_guard<std::mutex> lock(mutex);
        loaded = false;
        loadedPath.clear();
        lastError.clear();
        std::vector<unsigned char> bytes;
        if (!read_model_bytes(path, bytes)) return false;
        try {
            cv::dnn::Net candidate = cv::dnn::readNetFromONNX(bytes);
            if (candidate.empty()) { lastError = "OpenCV returned an empty network"; return false; }
            net = candidate;
            loadedPath = path;
            loaded = true;
            return true;
        } catch (const cv::Exception& e) {
            lastError = e.what();
            return false;
        } catch (const std::exception& e) {
            lastError = e.what();
            return false;
        }
    }

    static bool smoke_test(std::vector<int>& policyShape, std::vector<int>& wdlShape,
                           std::vector<float>& wdl) {
        std::lock_guard<std::mutex> lock(mutex);
        if (!loaded) { lastError = "Leela model is not loaded"; return false; }
        try {
            // Shape is NCHW: batch=1, planes=112, rows=8, columns=8.
            const int inputDims[4] = {1, 112, 8, 8};
            cv::Mat input = cv::Mat::zeros(4, inputDims, CV_32F);
            net.setInput(input, "/input/planes");
            std::vector<cv::Mat> outputs;
            net.forward(outputs, std::vector<cv::String>{"/output/policy", "/output/wdl"});
            if (outputs.size() != 2 || outputs[0].empty() || outputs[1].empty()) {
                lastError = "model did not return policy and WDL outputs"; return false;
            }
            if (outputs[0].type() != CV_32F || outputs[1].type() != CV_32F) {
                lastError = "policy/WDL outputs are not float32"; return false;
            }
            if (outputs[0].total() != 1858) {
                lastError = "policy output does not contain 1858 entries"; return false;
            }
            cv::Mat policy = outputs[0].isContinuous() ? outputs[0] : outputs[0].clone();
            const float* policyData = policy.ptr<float>();
            for (size_t i = 0; i < policy.total(); ++i) if (!std::isfinite(policyData[i])) {
                lastError = "policy output contains non-finite values"; return false;
            }
            policyShape.assign(outputs[0].size.p, outputs[0].size.p + outputs[0].dims);
            wdlShape.assign(outputs[1].size.p, outputs[1].size.p + outputs[1].dims);
            cv::Mat w = outputs[1].isContinuous() ? outputs[1] : outputs[1].clone();
            if (w.total() != 3) { lastError = "WDL output does not contain 3 values"; return false; }
            const float* p = w.ptr<float>();
            wdl.assign(p, p + 3);
            for (float x : wdl) if (!std::isfinite(x)) {
                lastError = "WDL output contains non-finite values"; return false;
            }
            return true;
        } catch (const cv::Exception& e) {
            lastError = e.what(); return false;
        } catch (const std::exception& e) {
            lastError = e.what(); return false;
        }
    }
}
#endif
