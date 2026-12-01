#include <opencv2/core.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

struct EdgeResults {
    cv::Mat firstMagnitude; // sqrt(f_x^2 + f_y^2), forward differences
    cv::Mat laplacian;      // signed second derivative
    cv::Mat sobelMagnitude; // sqrt(S_x^2 + S_y^2)
};

// Replicate the nearest pixel at the image boundary. This avoids artificial
// edges between the image and a padded black frame.
int pixel(const cv::Mat& image, int x, int y) {
    x = std::clamp(x, 0, image.cols - 1);
    y = std::clamp(y, 0, image.rows - 1);
    return image.ptr<unsigned char>(y)[x];
}

EdgeResults detectEdges(const cv::Mat& image) {
    if (image.empty() || image.type() != CV_8UC1)
        throw std::invalid_argument("Expected a nonempty 8-bit grayscale image.");

    EdgeResults result{cv::Mat(image.size(), CV_32F), cv::Mat(image.size(), CV_32F),
                       cv::Mat(image.size(), CV_32F)};
    for (int y = 0; y < image.rows; ++y) {
        for (int x = 0; x < image.cols; ++x) {
            const int a = pixel(image, x-1, y-1), b = pixel(image, x, y-1);
            const int c = pixel(image, x+1, y-1), d = pixel(image, x-1, y);
            const int e = pixel(image, x, y),     f = pixel(image, x+1, y);
            const int g = pixel(image, x-1, y+1), h = pixel(image, x, y+1);
            const int i = pixel(image, x+1, y+1);

            // Equations (1) and (2): forward finite differences.
            result.firstMagnitude.at<float>(y, x) = std::hypot(float(f-e), float(h-e));
            // Equation (5): f_xx + f_yy, preserving the sign for zero crossings.
            result.laplacian.at<float>(y, x) = float(d + f + b + h - 4*e);
            // Equations (6) and (7): the two 3x3 Sobel kernels.
            const int sx = (c-a) + 2*(f-d) + (i-g);
            const int sy = (a-g) + 2*(b-h) + (c-i);
            result.sobelMagnitude.at<float>(y, x) = std::hypot(float(sx), float(sy));
        }
    }
    return result;
}

float maximumAbs(const cv::Mat& image) {
    double minimum = 0, maximum = 0;
    cv::minMaxLoc(image, &minimum, &maximum);
    return float(std::max(std::abs(minimum), std::abs(maximum)));
}

// Map a response to 8 bits for display. A constant zero response stays black.
cv::Mat normalizedMagnitude(const cv::Mat& image) {
    cv::Mat absolute;
    cv::absdiff(image, cv::Scalar(0), absolute);
    const float maximum = maximumAbs(absolute);
    cv::Mat output;
    absolute.convertTo(output, CV_8U, maximum > 0 ? 255.0/maximum : 0.0);
    return output;
}

cv::Mat signedLaplacian(const cv::Mat& laplacian) {
    const float maximum = maximumAbs(laplacian);
    cv::Mat output;
    laplacian.convertTo(output, CV_8U, maximum > 0 ? 127.0/maximum : 0.0, 128);
    return output;
}

cv::Mat thresholdImage(const cv::Mat& normalized, int threshold) {
    cv::Mat output(normalized.size(), CV_8UC1);
    for (int y = 0; y < normalized.rows; ++y) {
        const auto* source = normalized.ptr<unsigned char>(y);
        auto* target = output.ptr<unsigned char>(y);
        for (int x = 0; x < normalized.cols; ++x)
            target[x] = source[x] > threshold ? 255 : 0;
    }
    return output;
}

// A sign change between neighboring Laplacian samples locates an edge.
// Mark both samples of a crossing; require at least one side to exceed the
// threshold to suppress tiny crossings caused by noise.
cv::Mat zeroCrossings(const cv::Mat& laplacian, int threshold) {
    const float maximum = maximumAbs(laplacian);
    cv::Mat output = cv::Mat::zeros(laplacian.size(), CV_8UC1);
    if (maximum == 0) return output;
    for (int y = 0; y < laplacian.rows; ++y) {
        for (int x = 0; x < laplacian.cols; ++x) {
            const float center = laplacian.at<float>(y, x);
            for (const cv::Point neighbor : {cv::Point(x+1, y), cv::Point(x, y+1)}) {
                if (neighbor.x >= laplacian.cols || neighbor.y >= laplacian.rows) continue;
                const float other = laplacian.at<float>(neighbor.y, neighbor.x);
                if (((center > 0 && other < 0) || (center < 0 && other > 0)) &&
                    std::max(std::abs(center), std::abs(other))*255.0/maximum > threshold) {
                    output.at<unsigned char>(y, x) = 255;
                    output.at<unsigned char>(neighbor.y, neighbor.x) = 255;
                }
            }
        }
    }
    return output;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(std::string("Verification failed: ") + message);
}

void selfTest() {
    const cv::Mat constant(5, 7, CV_8UC1, cv::Scalar(90));
    const auto flat = detectEdges(constant);
    require(maximumAbs(flat.firstMagnitude) == 0 && maximumAbs(flat.laplacian) == 0 &&
            maximumAbs(flat.sobelMagnitude) == 0, "constant image has no edges");
    require(cv::countNonZero(zeroCrossings(flat.laplacian, 40)) == 0,
            "constant image has no zero crossings");

    cv::Mat ramp(5, 5, CV_8UC1);
    for (int y = 0; y < ramp.rows; ++y)
        for (int x = 0; x < ramp.cols; ++x)
            ramp.at<unsigned char>(y, x) = static_cast<unsigned char>(10*x + 20*y);
    const auto linear = detectEdges(ramp);
    require(std::abs(linear.firstMagnitude.at<float>(2, 2) - std::hypot(10.f, 20.f)) < 1e-5,
            "first derivative of an affine ramp");
    require(linear.laplacian.at<float>(2, 2) == 0,
            "second derivative of an affine ramp");
    require(std::abs(linear.sobelMagnitude.at<float>(2, 2) - std::hypot(80.f, 160.f)) < 1e-5,
            "Sobel response of an affine ramp");

    cv::Mat step(7, 7, CV_8UC1);
    for (int y = 0; y < step.rows; ++y)
        for (int x = 0; x < step.cols; ++x)
            step.at<unsigned char>(y, x) = x >= 3 ? 100 : 0;
    const auto edge = detectEdges(step);
    require(edge.firstMagnitude.at<float>(3, 2) == 100 &&
            edge.firstMagnitude.at<float>(3, 3) == 0, "forward difference at a step");
    require(edge.laplacian.at<float>(3, 2) == 100 &&
            edge.laplacian.at<float>(3, 3) == -100, "Laplacian sign change at a step");
    require(edge.sobelMagnitude.at<float>(3, 2) == 400 &&
            edge.sobelMagnitude.at<float>(3, 3) == 400, "Sobel response at a step");
    const auto crossings = zeroCrossings(edge.laplacian, 40);
    require(crossings.at<unsigned char>(3, 2) == 255 &&
            crossings.at<unsigned char>(3, 3) == 255 &&
            crossings.at<unsigned char>(3, 0) == 0, "zero crossing mask");
    require(normalizedMagnitude(edge.firstMagnitude).at<unsigned char>(3, 2) == 255 &&
            signedLaplacian(edge.laplacian).at<unsigned char>(3, 2) == 255,
            "response normalization");
    std::cout << "Self-test OK: constant image, affine ramp, step edge, Sobel, zero crossing.\n";
}

cv::Mat overview(const cv::Mat& input, const cv::Mat& first, const cv::Mat& laplacian,
                 const cv::Mat& sobel) {
    constexpr int width = 640, height = 480, titleHeight = 32;
    cv::Mat canvas(2*(height+titleHeight), 2*width, CV_8UC3, cv::Scalar(32, 32, 32));
    const cv::Mat images[] = {input, first, laplacian, sobel};
    const char* labels[] = {"Input image", "First derivative", "Second derivative (Laplacian)",
                            "Sobel operator"};
    for (int i = 0; i < 4; ++i) {
        const int left = (i%2)*width, top = (i/2)*(height+titleHeight);
        const double scale = std::min(double(width)/images[i].cols, double(height)/images[i].rows);
        cv::Mat scaled, color;
        cv::resize(images[i], scaled, {}, scale, scale, cv::INTER_AREA);
        cv::cvtColor(scaled, color, cv::COLOR_GRAY2BGR);
        color.copyTo(canvas(cv::Rect(left+(width-color.cols)/2,
                                     top+titleHeight+(height-color.rows)/2,
                                     color.cols, color.rows)));
        cv::putText(canvas, labels[i], {left+12, top+23}, cv::FONT_HERSHEY_SIMPLEX,
                    0.6, cv::Scalar(245, 245, 245), 1, cv::LINE_AA);
    }
    return canvas;
}

struct Options {
    std::string input = "images/engine.png", output = ".";
    int threshold = 40;
    bool show = true, testsOnly = false;
};

Options parseOptions(int argc, char* argv[]) {
    Options options;
    bool hasInput = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--no-show") options.show = false;
        else if (argument == "--self-test") options.testsOnly = true;
        else if (argument == "--output" || argument == "--threshold") {
            if (++i == argc) throw std::invalid_argument("Missing value after " + argument);
            if (argument == "--output") options.output = argv[i];
            else {
                const std::string value = argv[i];
                std::size_t consumed = 0;
                options.threshold = std::stoi(value, &consumed);
                if (consumed != value.size() || options.threshold < 0 || options.threshold > 255)
                    throw std::invalid_argument("--threshold must be an integer from 0 to 255.");
            }
        } else if (argument == "--help" || argument == "-h") {
            std::cout << "Usage: dzo_edges [image-path] [--threshold 0..255] [--output directory]\n"
                      << "                 [--no-show] [--self-test]\n"
                      << "Default input: images/engine.png; default threshold: 40.\n";
            std::exit(0);
        } else if (!argument.empty() && argument[0] == '-') {
            throw std::invalid_argument("Unknown argument: " + argument);
        } else if (!hasInput) {
            options.input = argument;
            hasInput = true;
        } else throw std::invalid_argument("Only one input image may be specified.");
    }
    return options;
}

int main(int argc, char* argv[]) {
    try {
        const auto options = parseOptions(argc, argv);
        selfTest();
        if (options.testsOnly) return 0;
        const cv::Mat input = cv::imread(options.input, cv::IMREAD_GRAYSCALE);
        if (input.empty()) throw std::runtime_error("Cannot load input image: " + options.input);
        const auto result = detectEdges(input);
        const cv::Mat first = normalizedMagnitude(result.firstMagnitude);
        const cv::Mat laplacian = normalizedMagnitude(result.laplacian);
        const cv::Mat sobel = normalizedMagnitude(result.sobelMagnitude);
        const cv::Mat firstEdges = thresholdImage(first, options.threshold);
        const cv::Mat laplacianEdges = zeroCrossings(result.laplacian, options.threshold);
        const cv::Mat sobelEdges = thresholdImage(sobel, options.threshold);
        const auto directory = std::filesystem::path(options.output);
        std::filesystem::create_directories(directory);
        const auto save = [&](const char* name, const cv::Mat& image) {
            if (!cv::imwrite((directory/name).string(), image))
                throw std::runtime_error(std::string("Cannot save ") + name);
        };
        const cv::Mat comparison = overview(input, first, laplacian, sobel);
        save("image.png", input);
        save("first_derivative.png", first);
        save("laplacian.png", laplacian);
        save("laplacian_signed.png", signedLaplacian(result.laplacian));
        save("sobel.png", sobel);
        save("first_edges.png", firstEdges);
        save("laplacian_zero_crossings.png", laplacianEdges);
        save("sobel_edges.png", sobelEdges);
        save("result_images.png", comparison);
        std::ofstream report(directory/"metrics.txt");
        if (!report) throw std::runtime_error("Cannot save metrics.txt.");
        report << std::setprecision(8) << "Input: " << options.input
               << "\nSize: " << input.cols << " x " << input.rows
               << "\nThreshold (normalized 0..255): " << options.threshold
               << "\nMaximum first-derivative response: " << maximumAbs(result.firstMagnitude)
               << "\nMaximum absolute Laplacian: " << maximumAbs(result.laplacian)
               << "\nMaximum Sobel response: " << maximumAbs(result.sobelMagnitude)
               << "\nFirst-derivative edge pixels: " << cv::countNonZero(firstEdges)
               << "\nLaplacian zero-crossing pixels: " << cv::countNonZero(laplacianEdges)
               << "\nSobel edge pixels: " << cv::countNonZero(sobelEdges) << '\n';
        std::cout << "Saved results in " << std::filesystem::absolute(directory).string()
                  << "\nThreshold: " << options.threshold << "/255"
                  << "\nEdge pixels (first / Laplacian / Sobel): "
                  << cv::countNonZero(firstEdges) << " / " << cv::countNonZero(laplacianEdges)
                  << " / " << cv::countNonZero(sobelEdges) << '\n';
        if (options.show) {
            const std::string window = "DZO 10 - Edge detection";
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
