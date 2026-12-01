#include <opencv2/core.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

struct Gradient {
    cv::Mat magnitude;
    cv::Mat dx;
    cv::Mat dy;
};

int pixel(const cv::Mat& image, int x, int y) {
    return image.ptr<unsigned char>(std::clamp(y, 0, image.rows-1))
                            [std::clamp(x, 0, image.cols-1)];
}

Gradient centralDifferences(const cv::Mat& image) {
    if (image.empty() || image.type() != CV_8UC1)
        throw std::invalid_argument("Expected a nonempty 8-bit grayscale image.");
    Gradient result{cv::Mat(image.size(), CV_32F), cv::Mat(image.size(), CV_32F),
                    cv::Mat(image.size(), CV_32F)};
    for (int y = 0; y < image.rows; ++y) {
        for (int x = 0; x < image.cols; ++x) {
            // Equations (1) and (2) use this sign convention. Reversing both
            // components changes gradient direction by 180 degrees only.
            const float dx = (pixel(image, x-1, y)-pixel(image, x+1, y))/2.f;
            const float dy = (pixel(image, x, y-1)-pixel(image, x, y+1))/2.f;
            result.dx.at<float>(y, x) = dx;
            result.dy.at<float>(y, x) = dy;
            result.magnitude.at<float>(y, x) = std::hypot(dx, dy);
        }
    }
    return result;
}

float bilinear(const cv::Mat& image, float x, float y) {
    x = std::clamp(x, 0.f, float(image.cols-1));
    y = std::clamp(y, 0.f, float(image.rows-1));
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const int x1 = std::min(x0+1, image.cols-1), y1 = std::min(y0+1, image.rows-1);
    const float ax = x-x0, ay = y-y0;
    const float top = (1-ax)*image.at<float>(y0,x0) + ax*image.at<float>(y0,x1);
    const float bottom = (1-ax)*image.at<float>(y1,x0) + ax*image.at<float>(y1,x1);
    return (1-ay)*top + ay*bottom;
}

cv::Mat nonMaximumSuppression(const Gradient& gradient) {
    cv::Mat output = cv::Mat::zeros(gradient.magnitude.size(), CV_32F);
    for (int y = 0; y < output.rows; ++y) {
        for (int x = 0; x < output.cols; ++x) {
            const float dx = gradient.dx.at<float>(y,x);
            const float dy = gradient.dy.at<float>(y,x);
            const float peak = gradient.magnitude.at<float>(y,x);
            const float dominant = std::max(std::abs(dx), std::abs(dy));
            if (dominant == 0) continue;
            // One sample is exactly one pixel away on the dominant axis.
            // Bilinear sampling gives equations (4) and (5) for any octant.
            const float sx = dx/dominant, sy = dy/dominant;
            const float forward = bilinear(gradient.magnitude, x+sx, y+sy);
            const float backward = bilinear(gradient.magnitude, x-sx, y-sy);
            // A deterministic tie rule keeps just one pixel of a flat peak.
            if (peak > forward && peak >= backward) output.at<float>(y,x) = peak;
        }
    }
    return output;
}

cv::Mat normalizeResponse(const cv::Mat& response) {
    double maximum = 0;
    cv::minMaxLoc(response, nullptr, &maximum);
    cv::Mat result;
    response.convertTo(result, CV_8U, maximum > 0 ? 255.0/maximum : 0.0);
    return result;
}

struct Hysteresis {
    cv::Mat strong;
    cv::Mat weakCandidates;
    cv::Mat edges;
};

Hysteresis doubleThreshold(const cv::Mat& thinned, int low, int high) {
    if (thinned.empty() || thinned.type() != CV_8UC1 ||
        low < 0 || low >= high || high > 255)
        throw std::invalid_argument("Expected an 8-bit image and 0 <= low < high <= 255.");
    Hysteresis result{cv::Mat::zeros(thinned.size(), CV_8UC1),
                      cv::Mat::zeros(thinned.size(), CV_8UC1),
                      cv::Mat::zeros(thinned.size(), CV_8UC1)};
    std::vector<cv::Point> queue;
    queue.reserve(thinned.total()/8);
    for (int y = 0; y < thinned.rows; ++y) {
        for (int x = 0; x < thinned.cols; ++x) {
            const auto response = thinned.at<unsigned char>(y,x);
            if (response > high) {
                result.strong.at<unsigned char>(y,x) = 255;
                result.edges.at<unsigned char>(y,x) = 255;
                queue.emplace_back(x,y);
            } else if (response > low) {
                result.weakCandidates.at<unsigned char>(y,x) = 255;
            }
        }
    }
    // Breadth-first traversal is equivalent to recursive propagation, without
    // risking a stack overflow on a long connected contour.
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const auto point = queue[head];
        for (const cv::Point offset : {cv::Point(-1,0), cv::Point(1,0),
                                       cv::Point(0,-1), cv::Point(0,1)}) {
            const int nx = point.x+offset.x, ny = point.y+offset.y;
            if (nx < 0 || ny < 0 || nx >= thinned.cols || ny >= thinned.rows) continue;
            if (result.weakCandidates.at<unsigned char>(ny,nx) == 0 ||
                result.edges.at<unsigned char>(ny,nx) != 0) continue;
            result.edges.at<unsigned char>(ny,nx) = 255;
            queue.emplace_back(nx,ny);
        }
    }
    return result;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(std::string("Verification failed: ")+message);
}

void selfTest() {
    const cv::Mat flat(7, 7, CV_8UC1, cv::Scalar(80));
    const auto flatGradient = centralDifferences(flat);
    require(cv::countNonZero(flatGradient.magnitude) == 0 &&
            cv::countNonZero(nonMaximumSuppression(flatGradient)) == 0,
            "constant image has no edges");

    cv::Mat ramp(7, 7, CV_8UC1);
    for (int y = 0; y < ramp.rows; ++y)
        for (int x = 0; x < ramp.cols; ++x)
            ramp.at<unsigned char>(y,x) = static_cast<unsigned char>(10*x+20*y);
    const auto linear = centralDifferences(ramp);
    require(linear.dx.at<float>(3,3) == -10 && linear.dy.at<float>(3,3) == -20 &&
            std::abs(linear.magnitude.at<float>(3,3)-std::hypot(10.f,20.f)) < 1e-5,
            "central differences and gradient magnitude");
    cv::Mat interpolation(2, 2, CV_32F);
    interpolation.at<float>(0,0)=0; interpolation.at<float>(0,1)=10;
    interpolation.at<float>(1,0)=20; interpolation.at<float>(1,1)=30;
    require(std::abs(bilinear(interpolation, 0.25f, 0.5f)-12.5f)<1e-5,
            "linear interpolation of neighboring magnitudes");

    cv::Mat step(7, 7, CV_8UC1);
    for (int y=0; y<step.rows; ++y)
        for (int x=0; x<step.cols; ++x)
            step.at<unsigned char>(y,x) = x>=3 ? 100 : 0;
    const auto stepGradient = centralDifferences(step);
    const cv::Mat thin = nonMaximumSuppression(stepGradient);
    require(stepGradient.magnitude.at<float>(3,2)==50 &&
            stepGradient.magnitude.at<float>(3,3)==50 &&
            thin.at<float>(3,2)==50 && thin.at<float>(3,3)==0,
            "one-pixel-wide step after tie handling");

    cv::Mat candidates = cv::Mat::zeros(5, 6, CV_8UC1);
    candidates.at<unsigned char>(1,1)=90;  // strong seed
    candidates.at<unsigned char>(1,2)=50;  // connected weak
    candidates.at<unsigned char>(2,2)=50;  // connected through another weak
    candidates.at<unsigned char>(3,3)=50;  // diagonal only, must be rejected
    candidates.at<unsigned char>(3,5)=50;  // disconnected, must be rejected
    const auto classified = doubleThreshold(candidates, 30, 70);
    require(cv::countNonZero(classified.strong)==1 &&
            cv::countNonZero(classified.weakCandidates)==4 &&
            cv::countNonZero(classified.edges)==3 &&
            classified.edges.at<unsigned char>(3,3)==0,
            "four-neighbor hysteresis through weak chains");
    std::cout << "Self-test OK: central differences, interpolation, thinning, hysteresis.\n";
}

cv::Mat overview(const cv::Mat& input, const cv::Mat& gradient,
                 const cv::Mat& thin, const cv::Mat& edges) {
    constexpr int width=640, height=480, titleHeight=32;
    cv::Mat canvas(2*(height+titleHeight), 2*width, CV_8UC3, cv::Scalar(32,32,32));
    const cv::Mat images[] = {input, gradient, thin, edges};
    const char* labels[] = {"Input image", "Central-difference magnitude",
                            "Non-maximum suppression", "Double threshold + hysteresis"};
    for (int i=0; i<4; ++i) {
        const int left=(i%2)*width, top=(i/2)*(height+titleHeight);
        const double scale=std::min(double(width)/images[i].cols,
                                    double(height)/images[i].rows);
        cv::Mat scaled, color;
        cv::resize(images[i], scaled, {}, scale, scale, cv::INTER_AREA);
        cv::cvtColor(scaled, color, cv::COLOR_GRAY2BGR);
        color.copyTo(canvas(cv::Rect(left+(width-color.cols)/2,
                                     top+titleHeight+(height-color.rows)/2,
                                     color.cols, color.rows)));
        cv::putText(canvas, labels[i], {left+12,top+23}, cv::FONT_HERSHEY_SIMPLEX,
                    0.6, cv::Scalar(245,245,245), 1, cv::LINE_AA);
    }
    return canvas;
}

struct Options {
    std::string input="images/engine.png", output=".";
    int low=30, high=70;
    bool show=true, testsOnly=false;
};

int integer(const std::string& value) {
    std::size_t consumed=0;
    const int result=std::stoi(value, &consumed);
    if (consumed!=value.size()) throw std::invalid_argument("Expected an integer: "+value);
    return result;
}

Options parseOptions(int argc, char* argv[]) {
    Options options;
    bool hasInput=false;
    for (int i=1; i<argc; ++i) {
        const std::string argument=argv[i];
        if (argument=="--no-show") options.show=false;
        else if (argument=="--self-test") options.testsOnly=true;
        else if (argument=="--output" || argument=="--low" || argument=="--high") {
            if (++i==argc) throw std::invalid_argument("Missing value after "+argument);
            if (argument=="--output") options.output=argv[i];
            else if (argument=="--low") options.low=integer(argv[i]);
            else options.high=integer(argv[i]);
        } else if (argument=="--help" || argument=="-h") {
            std::cout << "Usage: dzo_thinning [image-path] [--low 0..254] [--high 1..255]\n"
                      << "                    [--output directory] [--no-show] [--self-test]\n"
                      << "Default input: images/engine.png; low/high thresholds: 30/70.\n";
            std::exit(0);
        } else if (!argument.empty() && argument[0]=='-') {
            throw std::invalid_argument("Unknown argument: "+argument);
        } else if (!hasInput) {
            options.input=argument;
            hasInput=true;
        } else throw std::invalid_argument("Only one input image may be specified.");
    }
    if (options.low<0 || options.low>=options.high || options.high>255)
        throw std::invalid_argument("Thresholds must satisfy 0 <= low < high <= 255.");
    return options;
}

int main(int argc, char* argv[]) {
    try {
        const auto options=parseOptions(argc, argv);
        selfTest();
        if (options.testsOnly) return 0;
        const cv::Mat input=cv::imread(options.input, cv::IMREAD_GRAYSCALE);
        if (input.empty()) throw std::runtime_error("Cannot load input image: "+options.input);
        const auto gradient=centralDifferences(input);
        const cv::Mat thinned=nonMaximumSuppression(gradient);
        const cv::Mat gradientDisplay=normalizeResponse(gradient.magnitude);
        const cv::Mat thinnedDisplay=normalizeResponse(thinned);
        const auto classified=doubleThreshold(thinnedDisplay, options.low, options.high);
        const auto directory=std::filesystem::path(options.output);
        std::filesystem::create_directories(directory);
        const auto save=[&](const char* name, const cv::Mat& image) {
            if (!cv::imwrite((directory/name).string(), image))
                throw std::runtime_error(std::string("Cannot save ")+name);
        };
        const cv::Mat comparison=overview(input, gradientDisplay, thinnedDisplay,
                                          classified.edges);
        save("image.png", input);
        save("gradient.png", gradientDisplay);
        save("thinned.png", thinnedDisplay);
        save("strong_edges.png", classified.strong);
        save("weak_candidates.png", classified.weakCandidates);
        save("edges.png", classified.edges);
        save("result_images.png", comparison);
        std::ofstream report(directory/"metrics.txt");
        if (!report) throw std::runtime_error("Cannot save metrics.txt.");
        report << "Input: " << options.input
               << "\nSize: " << input.cols << " x " << input.rows
               << "\nThresholds (normalized 0..255): low=" << options.low
               << ", high=" << options.high
               << "\nGradient maximum: " << cv::norm(gradient.magnitude, cv::NORM_INF)
               << "\nThinned maximum: " << cv::norm(thinned, cv::NORM_INF)
               << "\nNonzero gradient pixels: " << cv::countNonZero(gradient.magnitude)
               << "\nNonzero thinned pixels: " << cv::countNonZero(thinned)
               << "\nStrong pixels: " << cv::countNonZero(classified.strong)
               << "\nWeak candidate pixels: " << cv::countNonZero(classified.weakCandidates)
               << "\nFinal edge pixels: " << cv::countNonZero(classified.edges) << '\n';
        std::cout << "Saved results in " << std::filesystem::absolute(directory).string()
                  << "\nThresholds: " << options.low << " / " << options.high
                  << "\nFinal edge pixels: " << cv::countNonZero(classified.edges) << '\n';
        if (options.show) {
            const std::string window="DZO 11 - Edge thinning";
            cv::namedWindow(window, cv::WINDOW_NORMAL);
            cv::resizeWindow(window, 800, 640);
            cv::imshow(window, comparison);
            std::cout << "Press any key in the image window to close.\n";
            cv::waitKey(0);
            cv::destroyAllWindows();
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
