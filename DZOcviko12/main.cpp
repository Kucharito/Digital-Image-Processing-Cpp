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

constexpr int ANGLE_COUNT = 180; // 0, 1, ..., 179 degrees

cv::Mat rotation(const cv::Mat& image, int angleDegrees) {
    const cv::Point2f center((image.cols-1)/2.f, (image.rows-1)/2.f);
    const double radians=angleDegrees*CV_PI/180.0;
    const double cosine=std::cos(radians), sine=std::sin(radians);
    const cv::Matx23d matrix(cosine, sine,
                             (1-cosine)*center.x-sine*center.y,
                             -sine, cosine,
                             sine*center.x+(1-cosine)*center.y);
    cv::Mat result;
    cv::warpAffine(image, result, matrix, image.size(), cv::INTER_LINEAR,
                   cv::BORDER_CONSTANT, cv::Scalar(0));
    return result;
}

// Project along the x-axis: one sum for every row of the rotated image.
cv::Mat projectRows(const cv::Mat& image) {
    if (image.empty() || image.type() != CV_32FC1)
        throw std::invalid_argument("Projection expects a nonempty CV_32FC1 image.");
    cv::Mat projection(image.rows, 1, CV_32F);
    for (int y=0; y<image.rows; ++y) {
        const auto* row=image.ptr<float>(y);
        double sum=0;
        for (int x=0; x<image.cols; ++x) sum+=row[x];
        projection.at<float>(y,0)=float(sum);
    }
    return projection;
}

// Columns are projection angles; rows are detector positions.
cv::Mat makeSinogram(const cv::Mat& image) {
    if (image.empty() || image.type()!=CV_8UC1)
        throw std::invalid_argument("Expected a nonempty 8-bit grayscale image.");
    cv::Mat inputFloat;
    image.convertTo(inputFloat, CV_32F);
    cv::Mat sinogram(image.rows, ANGLE_COUNT, CV_32F);
    for (int angle=0; angle<ANGLE_COUNT; ++angle) {
        const cv::Mat projection=projectRows(rotation(inputFloat, angle));
        for (int y=0; y<image.rows; ++y)
            sinogram.at<float>(y,angle)=projection.at<float>(y,0);
    }
    return sinogram;
}

// Repeat each projection across x, rotate it back, and accumulate all angles.
cv::Mat backproject(const cv::Mat& sinogram, cv::Size size) {
    if (sinogram.empty() || sinogram.type()!=CV_32FC1 ||
        sinogram.rows!=size.height || size.width<=0 || size.height<=0)
        throw std::invalid_argument("Sinogram and reconstruction dimensions do not match.");
    cv::Mat accumulated=cv::Mat::zeros(size, CV_32F);
    cv::Mat repeated(size, CV_32F);
    for (int angle=0; angle<sinogram.cols; ++angle) {
        for (int y=0; y<size.height; ++y) {
            const float value=sinogram.at<float>(y,angle);
            std::fill(repeated.ptr<float>(y), repeated.ptr<float>(y)+size.width, value);
        }
        const cv::Mat rotatedBack=rotation(repeated, -angle);
        for (int y=0; y<size.height; ++y) {
            const auto* source=rotatedBack.ptr<float>(y);
            auto* target=accumulated.ptr<float>(y);
            for (int x=0; x<size.width; ++x) target[x]+=source[x];
        }
    }
    return accumulated;
}

cv::Mat normalizeForDisplay(const cv::Mat& image) {
    double minimum=0, maximum=0;
    cv::minMaxLoc(image, &minimum, &maximum);
    cv::Mat result;
    image.convertTo(result, CV_8U, maximum>minimum ? 255.0/(maximum-minimum) : 0.0,
                    maximum>minimum ? -minimum*255.0/(maximum-minimum) : 0.0);
    return result;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(std::string("Verification failed: ")+message);
}

void selfTest() {
    cv::Mat rows(3,4,CV_32F);
    const float values[] = {1,2,3,4, 0,0,5,0, 1,1,1,1};
    std::copy(values, values+12, rows.ptr<float>());
    const cv::Mat sums=projectRows(rows);
    require(sums.at<float>(0,0)==10 && sums.at<float>(1,0)==5 &&
            sums.at<float>(2,0)==4, "row projection uses float sums");
    const cv::Mat bright(1,4,CV_32F,cv::Scalar(200));
    require(projectRows(bright).at<float>(0,0)==800,
            "projection is not clipped to 8 bits");

    cv::Mat impulse=cv::Mat::zeros(7,7,CV_8UC1);
    impulse.at<unsigned char>(3,4)=100;
    const auto sinogram=makeSinogram(impulse);
    require(sinogram.size()==cv::Size(180,7) &&
            sinogram.at<float>(3,0)==100 && sinogram.at<float>(2,90)==100,
            "zero and ninety degree projections");
    cv::Mat oneProjection(5,1,CV_32F);
    for (int y=0; y<5; ++y) oneProjection.at<float>(y,0)=float(10*y);
    const cv::Mat reconstructed=backproject(oneProjection, cv::Size(5,5));
    for (int y=0; y<5; ++y)
        for (int x=0; x<5; ++x)
            require(reconstructed.at<float>(y,x)==10*y,
                    "zero-angle backprojection repeats each row");
    const cv::Mat black=cv::Mat::zeros(5,5,CV_8UC1);
    const auto zeroSinogram=makeSinogram(black);
    require(cv::countNonZero(zeroSinogram)==0 &&
            cv::countNonZero(backproject(zeroSinogram,black.size()))==0 &&
            cv::countNonZero(normalizeForDisplay(zeroSinogram))==0,
            "black input remains black without division by zero");
    std::cout << "Self-test OK: sums, 0/90-degree projections, backprojection, zero image.\n";
}

cv::Mat overview(const cv::Mat& input, const cv::Mat& sinogram,
                 const cv::Mat& reconstruction) {
    constexpr int width=360, height=240, titleHeight=32;
    cv::Mat canvas(height+titleHeight, 3*width, CV_8UC3, cv::Scalar(32,32,32));
    const cv::Mat images[] = {input, sinogram, reconstruction};
    const char* labels[] = {"Input image", "Sinogram: 0-179 degrees",
                            "Unfiltered backprojection"};
    for (int i=0; i<3; ++i) {
        const int left=i*width;
        const double scale=std::min(double(width)/images[i].cols,
                                    double(height)/images[i].rows);
        cv::Mat scaled, color;
        cv::resize(images[i], scaled, {}, scale, scale, cv::INTER_LINEAR);
        cv::cvtColor(scaled, color, cv::COLOR_GRAY2BGR);
        color.copyTo(canvas(cv::Rect(left+(width-color.cols)/2,
                                     titleHeight+(height-color.rows)/2,
                                     color.cols,color.rows)));
        cv::putText(canvas, labels[i], {left+12,23}, cv::FONT_HERSHEY_SIMPLEX,
                    0.6, cv::Scalar(245,245,245), 1, cv::LINE_AA);
    }
    return canvas;
}

struct Options {
    std::string input="images/input.png", output=".";
    bool show=true, testsOnly=false;
};

Options parseOptions(int argc, char* argv[]) {
    Options options;
    bool hasInput=false;
    for (int i=1; i<argc; ++i) {
        const std::string argument=argv[i];
        if (argument=="--no-show") options.show=false;
        else if (argument=="--self-test") options.testsOnly=true;
        else if (argument=="--output") {
            if (++i==argc) throw std::invalid_argument("Missing value after --output.");
            options.output=argv[i];
        } else if (argument=="--help" || argument=="-h") {
            std::cout << "Usage: dzo_backprojection [image-path] [--output directory]\n"
                      << "                          [--no-show] [--self-test]\n"
                      << "Default input: images/input.png; projections: 0..179 degrees.\n";
            std::exit(0);
        } else if (!argument.empty() && argument[0]=='-') {
            throw std::invalid_argument("Unknown argument: "+argument);
        } else if (!hasInput) {
            options.input=argument;
            hasInput=true;
        } else throw std::invalid_argument("Only one input image may be specified.");
    }
    return options;
}

int main(int argc, char* argv[]) {
    try {
        const auto options=parseOptions(argc,argv);
        selfTest();
        if (options.testsOnly) return 0;
        const cv::Mat input=cv::imread(options.input,cv::IMREAD_GRAYSCALE);
        if (input.empty()) throw std::runtime_error("Cannot load input image: "+options.input);
        const cv::Mat sinogram=makeSinogram(input);
        const cv::Mat reconstructed=backproject(sinogram,input.size());
        const cv::Mat sinogramDisplay=normalizeForDisplay(sinogram);
        cv::Mat sinogramPreview;
        cv::resize(sinogramDisplay,sinogramPreview,
                   cv::Size(2*sinogramDisplay.cols,sinogramDisplay.rows),
                   0,0,cv::INTER_LINEAR);
        const cv::Mat reconstructedDisplay=normalizeForDisplay(reconstructed);
        const auto directory=std::filesystem::path(options.output);
        std::filesystem::create_directories(directory);
        const auto save=[&](const char* name,const cv::Mat& image) {
            if (!cv::imwrite((directory/name).string(),image))
                throw std::runtime_error(std::string("Cannot save ")+name);
        };
        save("image.png",input);
        save("sinogram.png",sinogramPreview);
        save("backprojected.png",reconstructedDisplay);
        const cv::Mat comparison=overview(input,sinogramPreview,reconstructedDisplay);
        save("result_images.png",comparison);
        cv::FileStorage raw((directory/"data.yml.gz").string(),cv::FileStorage::WRITE);
        if (!raw.isOpened()) throw std::runtime_error("Cannot save data.yml.gz.");
        raw << "angle_start_degrees" << 0 << "angle_step_degrees" << 1
            << "angle_count" << ANGLE_COUNT << "sinogram" << sinogram
            << "backprojected" << reconstructed;
        raw.release();
        double sinoMin=0,sinoMax=0,backMin=0,backMax=0;
        cv::minMaxLoc(sinogram,&sinoMin,&sinoMax);
        cv::minMaxLoc(reconstructed,&backMin,&backMax);
        std::ofstream report(directory/"metrics.txt");
        if (!report) throw std::runtime_error("Cannot save metrics.txt.");
        report << "Input: " << options.input
               << "\nImage size: " << input.cols << " x " << input.rows
               << "\nAngles: 0..179 degrees, step 1 degree"
               << "\nSinogram size (angles x detectors): " << sinogram.cols
               << " x " << sinogram.rows
               << "\nRaw projection range: " << sinoMin << " .. " << sinoMax
               << "\nRaw backprojection range: " << backMin << " .. " << backMax << '\n';
        std::cout << "Saved results in " << std::filesystem::absolute(directory).string()
                  << "\nSinogram: " << sinogram.cols << " angles x " << sinogram.rows
                  << " detector positions\n";
        if (options.show) {
            const std::string window="DZO 12 - Backprojection";
            cv::namedWindow(window,cv::WINDOW_NORMAL);
            cv::resizeWindow(window,900,300);
            cv::imshow(window,comparison);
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
