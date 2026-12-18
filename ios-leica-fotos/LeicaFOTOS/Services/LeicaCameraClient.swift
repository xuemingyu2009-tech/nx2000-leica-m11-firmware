import Foundation
import CoreLocation

final class LeicaCameraClient {
    var baseURLString: String

    init(baseURLString: String = "http://192.168.0.1") {
        self.baseURLString = baseURLString.trimmingCharacters(in: CharacterSet(charactersIn: "/"))
    }

    private lazy var infoSession: URLSession = {
        let cfg = URLSessionConfiguration.default
        cfg.timeoutIntervalForRequest = 3.5
        cfg.timeoutIntervalForResource = 6.0
        cfg.waitsForConnectivity = false
        return URLSession(configuration: cfg)
    }()

    private lazy var session: URLSession = {
        let cfg = URLSessionConfiguration.default
        cfg.timeoutIntervalForRequest = 15.0
        cfg.timeoutIntervalForResource = 30.0
        cfg.waitsForConnectivity = false
        return URLSession(configuration: cfg)
    }()

    /// Shared throttled URLSession for SD thumbnails & previews so single-threaded NX2000 port 80 never drops connections.
    static let mediaSession: URLSession = {
        let cfg = URLSessionConfiguration.default
        cfg.httpMaximumConnectionsPerHost = 3
        cfg.timeoutIntervalForRequest = 20.0
        cfg.timeoutIntervalForResource = 45.0
        cfg.waitsForConnectivity = false
        cfg.urlCache = URLCache(memoryCapacity: 48 * 1024 * 1024, diskCapacity: 150 * 1024 * 1024)
        return URLSession(configuration: cfg)
    }()

    private func makeURL(_ path: String) throws -> URL {
        guard let url = URL(string: baseURLString + path) else {
            throw URLError(.badURL)
        }
        return url
    }

    func thumbnailURL(for photoID: String) -> URL? {
        let enc = photoID.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed) ?? photoID
        return URL(string: "\(baseURLString)/api/thumb/\(enc)")
    }

    func fullFileURL(for path: String, download: Bool = false) -> URL? {
        let enc = path.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed) ?? path
        return URL(string: "\(baseURLString)/api/file/\(enc)\(download ? "?dl=1" : "")")
    }

    func fetchInfo() async throws -> CameraInfo {
        let (data, resp) = try await infoSession.data(from: try makeURL("/api/info"))
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return try JSONDecoder().decode(CameraInfo.self, from: data)
    }

    func fetchPhotos(since lastID: String? = nil, sinceFilm: String? = nil, offset: Int? = nil, limit: Int? = nil, roll: Int? = nil) async throws -> CameraPhotosResponse {
        var params: [String] = []
        if let sid = lastID, !sid.isEmpty,
           let q = sid.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) {
            params.append("since=\(q)")
        }
        if let sf = sinceFilm, !sf.isEmpty,
           let q = sf.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) {
            params.append("since_film=\(q)")
        }
        if let off = offset {
            params.append("offset=\(off)")
        }
        if let lim = limit {
            params.append("limit=\(lim)")
        }
        if let r = roll, r > 0 {
            params.append("roll=\(r)")
        }
        let path = params.isEmpty ? "/api/photos" : "/api/photos?" + params.joined(separator: "&")
        let (data, resp) = try await session.data(from: try makeURL(path))
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return try JSONDecoder().decode(CameraPhotosResponse.self, from: data)
    }

    func syncGeo(epoch: Int, tzMinutes: Int, location: CLLocation?) async throws -> SyncGeoResponse {
        var req = URLRequest(url: try makeURL("/api/sync_geo"))
        req.httpMethod = "POST"
        req.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        var items: [URLQueryItem] = [
            URLQueryItem(name: "ts", value: "\(epoch)"),
            URLQueryItem(name: "tz", value: "\(tzMinutes)")
        ]
        if let loc = location, loc.horizontalAccuracy >= 0 && loc.horizontalAccuracy < 5000 {
            items.append(URLQueryItem(name: "lat", value: String(format: "%.6f", loc.coordinate.latitude)))
            items.append(URLQueryItem(name: "lon", value: String(format: "%.6f", loc.coordinate.longitude)))
            items.append(URLQueryItem(name: "alt", value: "\(Int(round(loc.altitude)))"))
            items.append(URLQueryItem(name: "acc", value: "\(Int(round(loc.horizontalAccuracy)))"))
        }
        var comps = URLComponents()
        comps.queryItems = items
        req.httpBody = comps.percentEncodedQuery?.data(using: .utf8)
        let (data, resp) = try await infoSession.data(for: req)
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return try JSONDecoder().decode(SyncGeoResponse.self, from: data)
    }

    func fetchEXIF(for photoID: String) async throws -> PhotoEXIF {
        let enc = photoID.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed) ?? photoID
        let (data, resp) = try await session.data(from: try makeURL("/api/exif/\(enc)"))
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return try JSONDecoder().decode(PhotoEXIF.self, from: data)
    }

    func fetchCameraLooks() async throws -> [CameraLookSlot] {
        let (data, resp) = try await session.data(from: try makeURL("/api/looks"))
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return try JSONDecoder().decode(CameraLooksResponse.self, from: data).slots
    }

    func installLook(_ preset: LeicaLookPreset, slot: Int) async throws {
        var req = URLRequest(url: try makeURL("/api/looks/install"))
        req.httpMethod = "POST"
        req.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        var comps = URLComponents()
        comps.queryItems = [
            URLQueryItem(name: "slot", value: "\(slot)"),
            URLQueryItem(name: "code", value: preset.code),
            URLQueryItem(name: "name", value: preset.cameraName),
            URLQueryItem(name: "desc", value: String(preset.cameraDesc.prefix(48))),
            URLQueryItem(name: "accent", value: preset.accentHex),
            URLQueryItem(name: "p", value: preset.cameraParamsCSV)
        ]
        req.httpBody = comps.percentEncodedQuery?.data(using: .utf8)
        let (_, resp) = try await session.data(for: req)
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
    }

    func deleteLook(slot: Int) async throws {
        var req = URLRequest(url: try makeURL("/api/looks/delete?slot=\(slot)"))
        req.httpMethod = "POST"
        let (_, resp) = try await session.data(for: req)
        guard (resp as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
    }
}
