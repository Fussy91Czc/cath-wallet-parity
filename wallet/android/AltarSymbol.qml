import QtQuick

Canvas {
    id: icon
    required property string kind
    width: 34
    height: 34
    Accessible.ignored: true

    onKindChanged: requestPaint()
    onPaint: {
        const pen = getContext("2d")
        pen.clearRect(0, 0, width, height)
        pen.save()
        pen.scale(width / 32, height / 32)
        pen.strokeStyle = "#131313"
        pen.lineWidth = 1.9
        pen.lineCap = "round"
        pen.lineJoin = "round"
        function line(points) {
            pen.beginPath()
            pen.moveTo(points[0], points[1])
            for (let i = 2; i < points.length; i += 2)
                pen.lineTo(points[i], points[i + 1])
            pen.stroke()
        }
        if (kind === "blessing") {
            line([16, 5, 16, 27])
            line([8, 13, 24, 13])
            line([6, 5, 9, 8])
            line([23, 8, 26, 5])
            line([3, 20, 7, 18])
            line([25, 18, 29, 20])
        } else if (kind === "sermon") {
            line([16, 10, 10, 7, 4, 7, 4, 24, 10, 24, 16, 27, 22, 24, 28, 24, 28, 7, 22, 7, 16, 10, 16, 27])
            line([7, 12, 11, 13])
            line([7, 17, 11, 18])
            line([21, 13, 25, 12])
            line([21, 18, 25, 17])
        } else if (kind === "cleansing") {
            pen.beginPath()
            pen.moveTo(16, 4)
            pen.bezierCurveTo(16, 7, 8, 14, 8, 20)
            pen.arc(16, 20, 8, Math.PI, 0, true)
            pen.bezierCurveTo(24, 14, 16, 7, 16, 4)
            pen.stroke()
            line([12, 20, 13, 23, 16, 24])
            line([25, 6, 25, 12])
            line([22, 9, 28, 9])
        } else if (kind === "redemption") {
            pen.beginPath()
            pen.arc(10, 11, 5, 0, Math.PI * 2)
            pen.stroke()
            line([14, 15, 25, 26, 28, 23, 25, 20, 22, 23])
            line([19, 5, 19, 10])
            line([17, 7.5, 21, 7.5])
        } else if (kind === "candle") {
            pen.beginPath()
            pen.moveTo(16, 3)
            pen.bezierCurveTo(25, 12, 19, 15, 16, 15)
            pen.bezierCurveTo(11, 15, 11, 10, 16, 3)
            pen.stroke()
            line([16, 15, 16, 18])
            line([11, 28, 11, 18, 21, 18, 21, 28])
            line([7, 28, 25, 28])
        }
        pen.restore()
    }
}
