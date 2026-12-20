FROM golang:1.26-alpine AS build
WORKDIR /src
COPY go.mod go.sum ./
RUN go mod download
COPY *.go ./
RUN CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o /out/opencode-go-buddy-backend .

FROM alpine:3.22
RUN apk add --no-cache ca-certificates tzdata \
    && adduser -D -H -u 10001 app
COPY --from=build /out/opencode-go-buddy-backend /usr/local/bin/opencode-go-buddy-backend
USER app
EXPOSE 8080
ENTRYPOINT ["/usr/local/bin/opencode-go-buddy-backend"]
